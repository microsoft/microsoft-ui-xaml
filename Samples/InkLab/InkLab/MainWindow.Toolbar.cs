// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using System;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;

namespace InkLab
{
    // Scenario 5: InkToolbar - InitialControls, placement, orientation, custom buttons, targets, stencils, events.
    public sealed partial class MainWindow
    {
        private InkToolbar? _toolbar;
        private int _customButtons;

        private void SetUpToolbarScenario() => BuildToolbar();

        private static InkToolbarInitialControls InitialControlsAt(int index) => index switch
        {
            1 => InkToolbarInitialControls.None,
            2 => InkToolbarInitialControls.PensOnly,
            3 => InkToolbarInitialControls.AllExceptPens,
            _ => InkToolbarInitialControls.All,
        };

        // InkToolbar reads InitialControls once, while it auto-populates, so a change needs a fresh toolbar.
        private void BuildToolbar()
        {
            if (_toolbar is not null)
            {
                ToolbarHost.Children.Remove(_toolbar);
            }
            _customButtons = 0;
            var toolbar = new InkToolbar { InitialControls = InitialControlsAt(InitialControlsBox.SelectedIndex) };
            toolbar.ActiveToolChanged += (s, _) =>
            {
                var target = s.TargetInkPresenter ?? s.TargetInkCanvas?.InkPresenter;
                Log($"Toolbar: ActiveToolChanged -> {DescribeTool(s.ActiveTool)}; target Mode={target?.InputProcessingConfiguration.Mode}");
            };
            toolbar.InkDrawingAttributesChanged += (s, _) =>
            {
                var a = s.InkDrawingAttributes;
                Log($"Toolbar: InkDrawingAttributesChanged -> color {a?.Color}, size {a?.Size.Width:0.#}, highlighter={a?.DrawAsHighlighter}, kind={a?.Kind}");
            };
            toolbar.EraseAllClicked += (_, _) => Log("Toolbar: EraseAllClicked (the target's strokes must be gone).");
            toolbar.IsStencilButtonCheckedChanged += (s, args) =>
                Log($"Toolbar: IsStencilButtonCheckedChanged kind={args.StencilKind}, IsStencilButtonChecked={s.IsStencilButtonChecked}, button={(args.StencilButton is null ? "null" : "set")}");
#if INK_STENCIL_PARITY
            toolbar.IsRulerButtonCheckedChanged += (s, _) => Log($"Toolbar: IsRulerButtonCheckedChanged -> {s.IsRulerButtonChecked}");
#endif
            // The tool buttons only exist once the toolbar has auto-populated.
            toolbar.Loaded += (_, _) => ApplyClearAllVisible();
            ToolbarHost.Children.Add(toolbar);
            _toolbar = toolbar;
            ApplyToolbarTarget();
            toolbar.ButtonFlyoutPlacement = (InkToolbarButtonFlyoutPlacement)Math.Max(0, FlyoutPlacementBox.SelectedIndex);
            toolbar.Orientation = VerticalToolbar.IsOn ? Orientation.Vertical : Orientation.Horizontal;
        }

        private static string DescribeTool(InkToolbarToolButton? tool) => tool is null ? "(none)" : $"{tool.ToolKind} ({tool.GetType().Name})";

        private void OnInitialControlsChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_ready) { return; }
            BuildToolbar();
            Log($"Toolbar: InitialControls={_toolbar!.InitialControls}; toolbar rebuilt with {_toolbar.Children.Count} child(ren) before auto-populate.");
        }

        private void OnFlyoutPlacementChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_ready || _toolbar is null) { return; }
            _toolbar.ButtonFlyoutPlacement = (InkToolbarButtonFlyoutPlacement)FlyoutPlacementBox.SelectedIndex;
            Log($"Toolbar: ButtonFlyoutPlacement={_toolbar.ButtonFlyoutPlacement}. Open a pen flyout: it must open on that side.");
        }

        private void OnOrientationToggled(object sender, RoutedEventArgs e)
        {
            if (_toolbar is null) { return; }
            _toolbar.Orientation = VerticalToolbar.IsOn ? Orientation.Vertical : Orientation.Horizontal;
            Log($"Toolbar: Orientation={_toolbar.Orientation}");
        }

        private void OnClearAllVisibleChanged(object sender, RoutedEventArgs e) => ApplyClearAllVisible();

        private void ApplyClearAllVisible()
        {
            if (_toolbar?.GetToolButton(InkToolbarTool.Eraser) is InkToolbarEraserButton eraser)
            {
                eraser.IsClearAllVisible = ClearAllVisible.IsChecked == true;
                if (_ready) { Log($"Toolbar: eraser IsClearAllVisible={eraser.IsClearAllVisible} (open the eraser flyout)."); }
            }
        }

        private void OnToolbarTargetChanged(object sender, SelectionChangedEventArgs e)
        {
            if (!_ready) { return; }
            ApplyToolbarTarget();
        }

        // TargetInkCanvas and TargetInkPresenter are alternatives; clear one before setting the other.
        private void ApplyToolbarTarget()
        {
            if (_toolbar is null) { return; }
            _toolbar.TargetInkCanvas = null;
            _toolbar.TargetInkPresenter = null;
            switch (TargetBox.SelectedIndex)
            {
                case 0: _toolbar.TargetInkCanvas = ToolCanvasA; break;
                case 1: _toolbar.TargetInkCanvas = ToolCanvasB; break;
                case 2: _toolbar.TargetInkPresenter = ToolCanvasA.InkPresenter; break;
                case 3: _toolbar.TargetInkPresenter = ToolCanvasB.InkPresenter; break;
            }
            if (_ready)
            {
                Log($"Toolbar: target = {TargetBox.SelectedItem}. Only that canvas must take the toolbar's pen/eraser; the other keeps its last attributes.");
            }
        }

        private void OnAddCustomPen(object sender, RoutedEventArgs e)
        {
            if (_toolbar is null) { return; }
            var button = new InkToolbarCustomPenButton
            {
                CustomPen = new CalligraphyPen(),
                Palette = new System.Collections.Generic.List<Brush>
                {
                    new SolidColorBrush(Microsoft.UI.Colors.DarkSlateBlue),
                    new SolidColorBrush(Microsoft.UI.Colors.DarkRed),
                    new SolidColorBrush(Microsoft.UI.Colors.Black),
                },
                MinStrokeWidth = 2,
                MaxStrokeWidth = 20,
                SelectedStrokeWidth = 8,
                SelectedBrushIndex = 0,
                ConfigurationContent = new InkToolbarPenConfigurationControl(),
                Content = new FontIcon { Glyph = "\uEDFB" },
            };
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(button, "Calligraphy pen");
            ToolTipService.SetToolTip(button, "Calligraphy pen (InkToolbarCustomPen)");
            _toolbar.Children.Add(button);
            _customButtons++;
            Log("Toolbar: added an InkToolbarCustomPenButton with a CalligraphyPen. Select it and draw: flat, 45-degree nib, no pressure.");
        }

        private void OnAddCustomTool(object sender, RoutedEventArgs e)
        {
            if (_toolbar is null) { return; }
            var button = new InkToolbarCustomToolButton
            {
                Content = new FontIcon { Glyph = "\uE8B3" },
                ConfigurationContent = new TextBlock { Text = "Custom tool settings (ConfigurationContent)", Margin = new Thickness(12) },
            };
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(button, "Custom tool");
            ToolTipService.SetToolTip(button, "InkToolbarCustomToolButton: ink input goes unprocessed");
            _toolbar.Children.Add(button);
            _customButtons++;
            Log("Toolbar: added an InkToolbarCustomToolButton. Selecting it must set the target's Mode to None.");
        }

        private void OnAddCustomToggle(object sender, RoutedEventArgs e)
        {
            if (_toolbar is null) { return; }
            var button = new InkToolbarCustomToggleButton { Content = new FontIcon { Glyph = "\uE7A6" } };
            Microsoft.UI.Xaml.Automation.AutomationProperties.SetName(button, "Custom toggle");
            button.Checked += (_, _) => Log("Toolbar: custom toggle checked.");
            button.Unchecked += (_, _) => Log("Toolbar: custom toggle unchecked.");
            _toolbar.Children.Add(button);
            _customButtons++;
            Log($"Toolbar: added an InkToolbarCustomToggleButton (GetToggleButton(Custom) => {(_toolbar.GetToggleButton(InkToolbarToggle.Custom) is null ? "null" : "found")}).");
        }

        private void OnAddRulerToggle(object sender, RoutedEventArgs e)
        {
            if (_toolbar is null) { return; }
            var button = new InkToolbarRulerButton();
            _toolbar.Children.Add(button);
            _customButtons++;
            Log("Toolbar: added an InkToolbarRulerButton (the legacy ruler toggle). Use 'IsRulerButtonChecked' or click it.");
        }

        private InkToolbarStencilButton? StencilButton => _toolbar?.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;

        private void ToggleStencil(InkToolbarStencilKind kind)
        {
            if (_toolbar is null) { return; }
            var stencil = StencilButton;
            if (stencil is null) { Log("Toolbar: no stencil button (InitialControls excludes it)."); return; }
            stencil.IsRulerItemVisible = true;
            stencil.IsProtractorItemVisible = true;
            var show = !(_toolbar.IsStencilButtonChecked && stencil.SelectedStencil == kind);
            stencil.SelectedStencil = kind;
            _toolbar.IsStencilButtonChecked = show;
            Log($"Toolbar: {kind} {(show ? "shown" : "hidden")} via the stencil button API; Ruler.IsVisible={stencil.Ruler?.IsVisible}, Protractor.IsVisible={stencil.Protractor?.IsVisible}. Ink along its edge must snap.");
        }

        private void OnToggleStencilRuler(object sender, RoutedEventArgs e) => ToggleStencil(InkToolbarStencilKind.Ruler);

        private void OnToggleStencilProtractor(object sender, RoutedEventArgs e) => ToggleStencil(InkToolbarStencilKind.Protractor);

        private void OnToggleRulerButton(object sender, RoutedEventArgs e)
        {
            if (_toolbar is null) { return; }
            var ruler = _toolbar.GetToggleButton(InkToolbarToggle.Ruler);
            _toolbar.IsRulerButtonChecked = !_toolbar.IsRulerButtonChecked;
#if INK_STENCIL_PARITY
            var shown = (ruler as InkToolbarRulerButton)?.Ruler?.IsVisible;
            Log($"Toolbar: IsRulerButtonChecked={_toolbar.IsRulerButtonChecked}; ruler button {(ruler is null ? "absent (add one)" : "present")}, RulerButton.Ruler.IsVisible={shown}");
#else
            Log($"Toolbar: IsRulerButtonChecked={_toolbar.IsRulerButtonChecked}; ruler button {(ruler is null ? "absent (add one)" : "present")}. (RulerButton.Ruler is not available in this build.)");
#endif
        }

        private void OnSelectPencil(object sender, RoutedEventArgs e)
        {
            if (_toolbar?.GetToolButton(InkToolbarTool.Pencil) is { } pencil)
            {
                _toolbar.ActiveTool = pencil;
            }
            else
            {
                Log("Toolbar: no pencil button (InitialControls excludes pens).");
            }
        }

        private void OnDumpToolbar(object sender, RoutedEventArgs e)
        {
            if (_toolbar is null) { return; }
            foreach (InkToolbarTool tool in Enum.GetValues(typeof(InkToolbarTool)))
            {
                var button = _toolbar.GetToolButton(tool);
                var extra = button is InkToolbarPenButton pen
                    ? $" palette={pen.Palette?.Count}, brush#{pen.SelectedBrushIndex}, width={pen.SelectedStrokeWidth:0.#} [{pen.MinStrokeWidth:0}-{pen.MaxStrokeWidth:0}]"
                    : button is InkToolbarEraserButton eraser ? $" IsClearAllVisible={eraser.IsClearAllVisible}" : "";
                Log($"Toolbar: GetToolButton({tool}) => {(button is null ? "null" : button.GetType().Name)}{extra}");
            }
            Log($"Toolbar: GetToggleButton(Ruler)={_toolbar.GetToggleButton(InkToolbarToggle.Ruler)?.GetType().Name ?? "null"}, GetMenuButton(Stencil)={StencilButton?.GetType().Name ?? "null"}");
            Log($"Toolbar: InitialControls={_toolbar.InitialControls}, Children={_toolbar.Children.Count}, custom added={_customButtons}, ActiveTool={DescribeTool(_toolbar.ActiveTool)}, Orientation={_toolbar.Orientation}, Placement={_toolbar.ButtonFlyoutPlacement}");
        }
    }
}
