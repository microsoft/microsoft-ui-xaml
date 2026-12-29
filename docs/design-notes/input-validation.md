# Input validation for {Binding}

`Validation` shows on an element that the data it is bound to is not valid. It has the API and the behavior of WPF's
`System.Windows.Controls.Validation`. The API is experimental.

```xml
<TextBox Text="{Binding Name, Mode=TwoWay}" />
```

If the source implements `INotifyDataErrorInfo` and has errors for `Name`, then `Validation.HasError` is true for the
`TextBox`, `Validation.Errors` has the errors, and the `TextBox` gets a red outline.

## API

| Member | Description |
|---|---|
| `Validation.HasError`, `Validation.Errors` | Read-only attached properties. `Errors` is empty, never null, when there are no errors. As in WPF, all elements of a thread without errors have the same empty object. It never changes, so it accepts `VectorChanged` handlers but does not keep them. With the first error, `Errors` becomes another object: to see that, watch the property or use `AddErrorHandler`. |
| `Validation.ErrorTemplate` | The `ControlTemplate` to show over an element with errors. Null shows nothing. |
| `Validation.AddErrorHandler`, `RemoveErrorHandler` | Handlers for the error event, which bubbles. |
| `Binding.ValidatesOnNotifyDataErrors` | Report `INotifyDataErrorInfo` errors. True by default, but the app has to turn the feature on. |
| `Binding.ValidatesOnExceptions` | Report exceptions from the source property's setter. False by default. |
| `Binding.NotifyOnValidationError` | Raise the error event. False by default. |
| `ValidationError` | `ErrorContent`, `BindingInError` and `Exception`. |

The feature is off by default, so that existing apps do not change. Apps turn it on with `XamlChangeId.BindingValidation` before
XAML starts. See [XamlOptionalChanges](../api-specs/XamlOptionalChanges/XamlOptionalChanges-Spec.md#bindingvalidation). Until then
`ValidatesOnNotifyDataErrors` is also true, as in WPF, but nothing is validated.

```cs
XamlOptionalChanges.EnableChange(XamlChangeId.BindingValidation);
```

## How it works

### Which errors a binding has

Each `BindingExpression` owns its errors, and `Validation.Errors` has those of all bindings of the element. A binding only
adds and removes its own errors. The code is in `BindingExpression_Validation.cpp`. A binding has two kinds of errors:

* **Data errors** come from two objects. One has the bound property, and is asked for that property's errors. The other is the
  property's value, and is asked for errors about itself, with an empty name. The binding listens to `ErrorsChanged` of both,
  unless it is a `OneTime` binding. For the first object the event's property name must be exactly the bound name (`Item[]`
  for an indexer). For the second, any event counts.
* **The update error** is from the last attempt to update the source: a value that could not be converted, or an exception from
  the setter. It is gone after the next successful update, or when the target is updated from the source. An exception from the
  app's own `IValueConverter` is not a validation error. The app gets it, as before.

When the data errors change, new ones are added before old ones are removed, so that replacing an error does not pass through
a state without errors. Errors that stay keep their `ValidationError` object.

Reporting an error can run app code, which can change the source or the binding again. So the errors are reported once the
target or the source has the new value, not during the transfer. When a binding is removed, `OnDetach` only disconnects it. Its
errors are removed by `OnDetached`, after the property has its new value. If an event handler fails, the update is finished
first.

Most steps of an update can run app code: event handlers, setters, property callbacks, `GetErrors` and the accessors of
`ErrorsChanged`. That code can start a newer update of the same binding. Two rules cover this:

* While a binding is attached, updated or detached, changes of the data errors and updates of the target are only recorded.
  `FinishTransfer` handles them when the outermost of these operations ends. By then a handler of the error event can remove the
  binding or correct the value. Errors from converting a value or from a setter are reported as soon as the value is rejected.
* Each update of the value has a revision, and an update that is not the latest one anymore leaves the value alone. The other
  state is read again after each call.

A successful edit also reads the errors again, as in WPF, for models that do not raise `ErrorsChanged`.

A binding creates its `BindingValidationState` only when a source implements `INotifyDataErrorInfo` or an update fails. For all
other bindings the cost is a query for that interface when the source or value changes, and a few more fields in each
binding expression and path step.

### Threads

`ErrorsChanged` can be raised on any thread. The handler checks the property name there, and then continues on the
binding's thread. Several events that arrive before that are handled once.

### The error event

The event tells what happened to one error, not whether the element is valid. When one error replaces another, the order is
Added, then Removed, as in WPF. So handlers should check `Validation.HasError`, and not take Removed as a sign that all is well.

It is raised synchronously, by the framework: handlers expect `Validation.Errors` to match the event, and core routed events are
queued. The route is the element and its parents. `Handled` stops it.

If a handler, or a callback for `HasError` or `Errors`, removes an error while it is being added, then handlers that come later get
Removed before Added. WPF has the same order.

### The error template

WPF has adorner layers. Here, `ValidationErrorVisual.cpp` uses a `LayoutTransitionElement`, as the high-visibility focus
rectangle does:

* The template is hosted by a `ContentControl` in the internal attached property `Validation.ErrorVisual`. It enters and leaves the
  tree with the element, but apps do not see it among the element's children.
* It is arranged with the size of the element, and measured again when only the template changes. It does not affect the
  element's own layout.
* It is drawn by the content of the nearest scroll viewport, popup or island. So siblings do not cover it, it scrolls and is
  clipped with the element, and it stays below popups. WPF has its adorner layers in the same places. As in WPF, the outline does
  not get the opacity of the element's ancestors.

The template's `DataContext` is `Validation.Errors`, so `{Binding [0].ErrorContent}` is the first message.

The default template is `DefaultValidationErrorTemplate` in generic.xaml. Its brush, thickness and margin are theme resources
that start with `ValidationErrorBorder`. The color is the one that WinUI has for critical messages,
`SystemFillColorCriticalBrush`. The default outline also adapts to the element:

* Its corners follow the element's `CornerRadius`, plus one pixel because the outline is outside of the element. Square corners
  stay square, and elements without that property get a square outline.
* It leaves out the header and the description of a control: the template parts `HeaderContentPresenter` at the top and
  `DescriptionPresenter` at the bottom, which all built-in controls use. If a template has something beside these parts, the
  outline goes around the whole element.

The template gets both from the `ContentControl` that hosts it, as `CornerRadius` and `Padding`. An `ErrorTemplate` that the app sets
always gets the size of the whole element, as in WPF, and neither of the two.

### UI Automation

While an element has errors, `IsDataValidForForm` is false and `HelpText` has the messages, one per line and without repetitions. If the app sets one of
these properties, also to an empty text, clients get the app's value. An error replaces the placeholder text that a `ComboBox`
otherwise has as its `HelpText`.

### Relation to IInputValidationControl

`TextBox` and a few other controls have an older, private validation feature for `{x:Bind}`. It is unchanged and independent. It stays
private because the XAML compiler generates different code for `{x:Bind}` as soon as it can see that interface.

## Differences from WPF

| WPF | WinUI |
|---|---|
| Always on | The app opts in. |
| `Validation.ErrorEvent`, `Validation.Error="..."` in markup, and `handledEventsToo` | Use `AddErrorHandler`. |
| `RemoveErrorHandler` accepts an equal delegate | It needs the same delegate object, as `UIElement.RemoveHandler` does. Keep it in a variable: C# creates a new one each time that a method name is used. A handler that is not removed keeps its owner alive as long as the element. |
| `ValidationError.Exception` is the exception that was thrown | It is an `HRESULT`. .NET apps see a new exception of the matching type, without the original message, which is in `ErrorContent`. |
| If a handler of the error event changes the model's errors during an update, the element can get duplicated or outdated errors | It has the model's latest errors. |
| If a handler of the error event sets a new value while the binding is being updated, WPF can overwrite it, or not pass it on to the source | The handler's value stays, in both the target and the source. |
| If the setter of the bound property changes the `DataContext`, the target and the errors stay those of the old source | They are those of the new source. |
| If the setter selects another object in the binding's path and then fails, the binding stays with the old object until the next update | It is already bound to the new object and has its errors. The target keeps the text. |
| A handler of the error event can set `TextBox.Text` while `Text` is changing | `TextBox` ignores that, with or without a binding. Other properties work, and so does setting `Text` later. |
| `AdornedElementPlaceholder` | The template gets the element's size. Use a negative margin to draw outside of it, and leave out `TargetType`. |
| `ValidationRules`, `RuleInError`, `BindingGroup`, `IDataErrorInfo` | Not available. |
| The message of a conversion error depends on `ValidatesOnExceptions` | It is always "Value '...' could not be converted." |
| `ErrorContent` can be null | .NET sources: the projection of `INotifyDataErrorInfo` leaves out null errors. |
| If `GetErrors` throws, the errors stay | The same, except for `NullReferenceException` and `ArgumentNullException`, which count as no errors. The projection throws the latter when `GetErrors` returns null. |
| An element that is removed from the tree and added again loses the outline | The outline comes back. |
| The default outline is always red | It has the critical color of the theme. In high contrast that is the system text color, because red may not stand out from the colors that the user chose, and the outline is two pixels wide. |
| The default outline is a rectangle around the whole element | It has the corners of the element, and does not go around the header and the description. WPF controls do not have these. |
| A handler of the error event that sets a binding on a property while its old binding is being removed loses the new one, and one that removes the binding during a source update causes an internal error | Both work. |
| If a handler of the error event throws, the exception is lost and the errors can be incomplete | The errors are updated completely, and then the code that caused the change gets the exception. |
| If a model's `ErrorsChanged` event cannot be subscribed to, setting the binding fails | The binding works. Its errors are read with each new value. |
| UI Automation clients do not get the errors | See above. |
