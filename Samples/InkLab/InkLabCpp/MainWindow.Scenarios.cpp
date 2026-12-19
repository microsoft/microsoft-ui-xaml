// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

// Scenarios 5-10: toolbar, input, drawing attributes, selection, two surfaces, accessibility report.

#include "pch.h"
#include "MainWindow.xaml.h"
#include "CalligraphyPen.h"
#include "Helpers.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Automation;
using namespace Microsoft::UI::Xaml::Automation::Peers;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Windows::Foundation;
using namespace InkLabHelpers;
namespace Inking = Windows::UI::Input::Inking;
using XamlPolyline = Microsoft::UI::Xaml::Shapes::Polyline;
using Windows::UI::Core::CoreInputDeviceTypes;
using Windows::UI::Core::PointerEventArgs;
using WetArgs = Windows::UI::Input::Inking::Core::CoreWetStrokeUpdateEventArgs;

namespace winrt::InkLabCpp::implementation
{
    // ---- 5. InkToolbar ----------------------------------------------------------------------

    namespace
    {
        InkToolbarInitialControls InitialControlsAt(int index)
        {
            switch (index)
            {
            case 1: return InkToolbarInitialControls::None;
            case 2: return InkToolbarInitialControls::PensOnly;
            case 3: return InkToolbarInitialControls::AllExceptPens;
            default: return InkToolbarInitialControls::All;
            }
        }

        std::wstring DescribeTool(InkToolbarToolButton const& tool)
        {
            return tool ? std::wstring(ToolName(tool.ToolKind())) + L" (" + ShortClassName(tool) + L")" : L"(none)";
        }

        FontIcon Glyph(wchar_t const* glyph)
        {
            FontIcon icon;
            icon.Glyph(glyph);
            return icon;
        }
    }

    void MainWindow::SetUpToolbarScenario()
    {
        BuildToolbar();
    }

    // InkToolbar reads InitialControls once, while it auto-populates, so a change needs a fresh toolbar.
    void MainWindow::BuildToolbar()
    {
        if (m_toolbar)
        {
            uint32_t index;
            if (ToolbarHost().Children().IndexOf(m_toolbar, index))
            {
                ToolbarHost().Children().RemoveAt(index);
            }
        }
        m_customButtons = 0;
        InkToolbar toolbar;
        toolbar.InitialControls(InitialControlsAt(InitialControlsBox().SelectedIndex()));
        toolbar.ActiveToolChanged([this](InkToolbar const& s, auto&&)
        {
            auto target = s.TargetInkPresenter() ? s.TargetInkPresenter() : (s.TargetInkCanvas() ? s.TargetInkCanvas().InkPresenter() : nullptr);
            Log(L"Toolbar: ActiveToolChanged -> " + DescribeTool(s.ActiveTool()) + L"; target Mode=" +
                (target ? ModeName(target.InputProcessingConfiguration().Mode()) : L"(no target)"));
        });
        toolbar.InkDrawingAttributesChanged([this](InkToolbar const& s, auto&&)
        {
            auto a = s.InkDrawingAttributes();
            if (a)
            {
                Log(L"Toolbar: InkDrawingAttributesChanged -> color " + ColorText(a.Color()) + Fmt(L", size %.1f, highlighter=%s, kind=%s",
                    a.Size().Width, B(a.DrawAsHighlighter()), AttributesKindName(a.Kind())));
            }
        });
        toolbar.EraseAllClicked([this](auto&&, auto&&) { Log(L"Toolbar: EraseAllClicked (the target's strokes must be gone)."); });
        toolbar.IsStencilButtonCheckedChanged([this](InkToolbar const& s, InkToolbarIsStencilButtonCheckedChangedEventArgs const& args)
        {
            Log(Fmt(L"Toolbar: IsStencilButtonCheckedChanged kind=%s, IsStencilButtonChecked=%s, button=%s",
                StencilKindName(args.StencilKind()), B(s.IsStencilButtonChecked()), args.StencilButton() ? L"set" : L"null"));
        });
#ifdef INK_STENCIL_PARITY
        toolbar.IsRulerButtonCheckedChanged([this](InkToolbar const& s, auto&&)
        {
            Log(Fmt(L"Toolbar: IsRulerButtonCheckedChanged -> %s", B(s.IsRulerButtonChecked())));
        });
#endif
        // The tool buttons only exist once the toolbar has auto-populated.
        toolbar.Loaded([this](auto&&, auto&&) { ApplyClearAllVisible(); });
        ToolbarHost().Children().Append(toolbar);
        m_toolbar = toolbar;
        ApplyToolbarTarget();
        toolbar.ButtonFlyoutPlacement(static_cast<InkToolbarButtonFlyoutPlacement>(std::max(0, FlyoutPlacementBox().SelectedIndex())));
        toolbar.Orientation(VerticalToolbar().IsOn() ? Orientation::Vertical : Orientation::Horizontal);
    }

    void MainWindow::OnInitialControlsChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (!m_ready) { return; }
        BuildToolbar();
        Log(Fmt(L"Toolbar: InitialControls=%s; toolbar rebuilt with %u child(ren) before auto-populate.",
            InitialControlsName(m_toolbar.InitialControls()), m_toolbar.Children().Size()));
    }

    void MainWindow::OnFlyoutPlacementChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (!m_ready || !m_toolbar) { return; }
        m_toolbar.ButtonFlyoutPlacement(static_cast<InkToolbarButtonFlyoutPlacement>(FlyoutPlacementBox().SelectedIndex()));
        Log(Fmt(L"Toolbar: ButtonFlyoutPlacement=%s. Open a pen flyout: it must open on that side.", PlacementName(m_toolbar.ButtonFlyoutPlacement())));
    }

    void MainWindow::OnOrientationToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        m_toolbar.Orientation(VerticalToolbar().IsOn() ? Orientation::Vertical : Orientation::Horizontal);
        Log(Fmt(L"Toolbar: Orientation=%s", m_toolbar.Orientation() == Orientation::Vertical ? L"Vertical" : L"Horizontal"));
    }

    void MainWindow::OnClearAllVisibleChanged(IInspectable const&, RoutedEventArgs const&)
    {
        ApplyClearAllVisible();
    }

    void MainWindow::ApplyClearAllVisible()
    {
        if (!m_toolbar) { return; }
        if (auto eraser = m_toolbar.GetToolButton(InkToolbarTool::Eraser).try_as<InkToolbarEraserButton>())
        {
            eraser.IsClearAllVisible(IsOn(ClearAllVisible()));
            if (m_ready)
            {
                Log(Fmt(L"Toolbar: eraser IsClearAllVisible=%s (open the eraser flyout).", B(eraser.IsClearAllVisible())));
            }
        }
    }

    void MainWindow::OnToolbarTargetChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (!m_ready) { return; }
        ApplyToolbarTarget();
    }

    // TargetInkCanvas and TargetInkPresenter are alternatives; clear one before setting the other.
    void MainWindow::ApplyToolbarTarget()
    {
        if (!m_toolbar) { return; }
        m_toolbar.TargetInkCanvas(nullptr);
        m_toolbar.TargetInkPresenter(nullptr);
        switch (TargetBox().SelectedIndex())
        {
        case 0: m_toolbar.TargetInkCanvas(ToolCanvasA()); break;
        case 1: m_toolbar.TargetInkCanvas(ToolCanvasB()); break;
        case 2: m_toolbar.TargetInkPresenter(ToolCanvasA().InkPresenter()); break;
        case 3: m_toolbar.TargetInkPresenter(ToolCanvasB().InkPresenter()); break;
        }
        if (m_ready)
        {
            Log(L"Toolbar: target = " + SelectedText(TargetBox()) + L". Only that canvas must take the toolbar's pen/eraser; the other keeps its last attributes.");
        }
    }

    void MainWindow::OnAddCustomPen(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        InkToolbarCustomPenButton button;
        button.CustomPen(winrt::InkLabCpp::CalligraphyPen());
        button.Palette(single_threaded_vector<Brush>({
            SolidColorBrush(Microsoft::UI::Colors::DarkSlateBlue()),
            SolidColorBrush(Microsoft::UI::Colors::DarkRed()),
            SolidColorBrush(Microsoft::UI::Colors::Black()) }));
        button.MinStrokeWidth(2);
        button.MaxStrokeWidth(20);
        button.SelectedStrokeWidth(8);
        button.SelectedBrushIndex(0);
        button.ConfigurationContent(InkToolbarPenConfigurationControl());
        button.Content(Glyph(L"\uEDFB"));
        AutomationProperties::SetName(button, L"Calligraphy pen");
        ToolTipService::SetToolTip(button, box_value(L"Calligraphy pen (InkToolbarCustomPen)"));
        m_toolbar.Children().Append(button);
        m_customButtons++;
        Log(L"Toolbar: added an InkToolbarCustomPenButton with a CalligraphyPen. Select it and draw: flat, 45-degree nib, no pressure.");
    }

    void MainWindow::OnAddCustomTool(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        InkToolbarCustomToolButton button;
        button.Content(Glyph(L"\uE8B3"));
        TextBlock settings;
        settings.Text(L"Custom tool settings (ConfigurationContent)");
        settings.Margin(ThicknessHelper::FromUniformLength(12));
        button.ConfigurationContent(settings);
        AutomationProperties::SetName(button, L"Custom tool");
        ToolTipService::SetToolTip(button, box_value(L"InkToolbarCustomToolButton: ink input goes unprocessed"));
        m_toolbar.Children().Append(button);
        m_customButtons++;
        Log(L"Toolbar: added an InkToolbarCustomToolButton. Selecting it must set the target's Mode to None.");
    }

    void MainWindow::OnAddCustomToggle(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        InkToolbarCustomToggleButton button;
        button.Content(Glyph(L"\uE7A6"));
        AutomationProperties::SetName(button, L"Custom toggle");
        button.Checked([this](auto&&, auto&&) { Log(L"Toolbar: custom toggle checked."); });
        button.Unchecked([this](auto&&, auto&&) { Log(L"Toolbar: custom toggle unchecked."); });
        m_toolbar.Children().Append(button);
        m_customButtons++;
        Log(Fmt(L"Toolbar: added an InkToolbarCustomToggleButton (GetToggleButton(Custom) => %s).",
            m_toolbar.GetToggleButton(InkToolbarToggle::Custom) ? L"found" : L"null"));
    }

    void MainWindow::OnAddRulerToggle(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        m_toolbar.Children().Append(InkToolbarRulerButton());
        m_customButtons++;
        Log(L"Toolbar: added an InkToolbarRulerButton (the legacy ruler toggle). Use 'IsRulerButtonChecked' or click it.");
    }

    InkToolbarStencilButton MainWindow::StencilButton()
    {
        if (!m_toolbar) { return nullptr; }
        auto menu = m_toolbar.GetMenuButton(InkToolbarMenuKind::Stencil);
        return menu ? menu.try_as<InkToolbarStencilButton>() : nullptr;
    }

    void MainWindow::ToggleStencil(InkToolbarStencilKind kind)
    {
        if (!m_toolbar) { return; }
        auto stencil = StencilButton();
        if (!stencil) { Log(L"Toolbar: no stencil button (InitialControls excludes it)."); return; }
        stencil.IsRulerItemVisible(true);
        stencil.IsProtractorItemVisible(true);
        bool show = !(m_toolbar.IsStencilButtonChecked() && stencil.SelectedStencil() == kind);
        stencil.SelectedStencil(kind);
        m_toolbar.IsStencilButtonChecked(show);
        auto ruler = stencil.Ruler();
        auto protractor = stencil.Protractor();
        Log(Fmt(L"Toolbar: %s %s via the stencil button API; Ruler.IsVisible=%s, Protractor.IsVisible=%s. Ink along its edge must snap.",
            StencilKindName(kind), show ? L"shown" : L"hidden",
            ruler ? B(ruler.IsVisible()) : L"(null)", protractor ? B(protractor.IsVisible()) : L"(null)"));
    }

    void MainWindow::OnToggleStencilRuler(IInspectable const&, RoutedEventArgs const&)
    {
        ToggleStencil(InkToolbarStencilKind::Ruler);
    }

    void MainWindow::OnToggleStencilProtractor(IInspectable const&, RoutedEventArgs const&)
    {
        ToggleStencil(InkToolbarStencilKind::Protractor);
    }

    void MainWindow::OnToggleRulerButton(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        auto ruler = m_toolbar.GetToggleButton(InkToolbarToggle::Ruler);
        m_toolbar.IsRulerButtonChecked(!m_toolbar.IsRulerButtonChecked());
#ifdef INK_STENCIL_PARITY
        std::wstring shown = L"(null)";
        if (auto rulerButton = ruler.try_as<InkToolbarRulerButton>(); rulerButton && rulerButton.Ruler())
        {
            shown = B(rulerButton.Ruler().IsVisible());
        }
        Log(Fmt(L"Toolbar: IsRulerButtonChecked=%s; ruler button %s, RulerButton.Ruler.IsVisible=", B(m_toolbar.IsRulerButtonChecked()),
            ruler ? L"present" : L"absent (add one)") + shown);
#else
        Log(Fmt(L"Toolbar: IsRulerButtonChecked=%s; ruler button %s. (RulerButton.Ruler is not available in this build.)",
            B(m_toolbar.IsRulerButtonChecked()), ruler ? L"present" : L"absent (add one)"));
#endif
    }

    void MainWindow::OnSelectPencil(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        if (auto pencil = m_toolbar.GetToolButton(InkToolbarTool::Pencil))
        {
            m_toolbar.ActiveTool(pencil);
        }
        else
        {
            Log(L"Toolbar: no pencil button (InitialControls excludes pens).");
        }
    }

    void MainWindow::OnDumpToolbar(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_toolbar) { return; }
        for (auto tool : { InkToolbarTool::BallpointPen, InkToolbarTool::Pencil, InkToolbarTool::Highlighter, InkToolbarTool::Eraser,
                           InkToolbarTool::CustomPen, InkToolbarTool::CustomTool })
        {
            auto button = m_toolbar.GetToolButton(tool);
            std::wstring extra;
            if (auto pen = button.try_as<InkToolbarPenButton>())
            {
                extra = Fmt(L" palette=%u, brush#%d, width=%.1f [%.0f-%.0f]", pen.Palette() ? pen.Palette().Size() : 0u,
                    pen.SelectedBrushIndex(), pen.SelectedStrokeWidth(), pen.MinStrokeWidth(), pen.MaxStrokeWidth());
            }
            else if (auto eraser = button.try_as<InkToolbarEraserButton>())
            {
                extra = Fmt(L" IsClearAllVisible=%s", B(eraser.IsClearAllVisible()));
            }
            Log(L"Toolbar: GetToolButton(" + std::wstring(ToolName(tool)) + L") => " + (button ? ShortClassName(button) : L"null") + extra);
        }
        auto toggle = m_toolbar.GetToggleButton(InkToolbarToggle::Ruler);
        auto stencil = StencilButton();
        Log(L"Toolbar: GetToggleButton(Ruler)=" + (toggle ? ShortClassName(toggle) : L"null") + L", GetMenuButton(Stencil)=" + (stencil ? ShortClassName(stencil) : L"null"));
        Log(Fmt(L"Toolbar: InitialControls=%s, Children=%u, custom added=%d, ActiveTool=", InitialControlsName(m_toolbar.InitialControls()),
            m_toolbar.Children().Size(), m_customButtons) + DescribeTool(m_toolbar.ActiveTool()) +
            Fmt(L", Orientation=%s, Placement=%s", m_toolbar.Orientation() == Orientation::Vertical ? L"Vertical" : L"Horizontal",
                PlacementName(m_toolbar.ButtonFlyoutPlacement())));
    }

    // ---- 6. Input ---------------------------------------------------------------------------

    namespace
    {
        std::wstring Pos(PointerEventArgs const& a)
        {
            auto p = a.CurrentPoint().Position();
            return Fmt(L"(%.0f,%.0f)", p.X, p.Y);
        }

        wchar_t const* DeviceName(PointerEventArgs const& a)
        {
            switch (a.CurrentPoint().PointerDevice().PointerDeviceType())
            {
            case Windows::Devices::Input::PointerDeviceType::Touch: return L"Touch";
            case Windows::Devices::Input::PointerDeviceType::Pen: return L"Pen";
            default: return L"Mouse";
            }
        }
    }

    void MainWindow::SetUpInputScenario()
    {
        auto presenter = InputCanvas().InkPresenter();
        auto strokeInput = presenter.StrokeInput();
        strokeInput.StrokeStarted([this, presenter](InkStrokeInput const& s, PointerEventArgs const& a)
        {
            m_strokeContinued = 0;
            LogInput(L"StrokeInput.StrokeStarted at " + Pos(a) + L" (" + DeviceName(a) + L"), back-pointer ok=" + B(Same(s.InkPresenter(), presenter)));
        });
        strokeInput.StrokeContinued([this](auto&&, auto&&) { m_strokeContinued++; });
        strokeInput.StrokeEnded([this](auto&&, PointerEventArgs const& a) { LogInput(L"StrokeInput.StrokeEnded at " + Pos(a) + Fmt(L" after %d StrokeContinued", m_strokeContinued)); });
        strokeInput.StrokeCanceled([this](auto&&, PointerEventArgs const& a) { LogInput(L"StrokeInput.StrokeCanceled at " + Pos(a)); });

        auto unprocessed = presenter.UnprocessedInput();
        unprocessed.PointerEntered([this](auto&&, PointerEventArgs const& a) { LogInput(L"UnprocessedInput.PointerEntered at " + Pos(a)); });
        unprocessed.PointerHovered([this](auto&&, auto&&) { m_unprocessedMoves++; });
        unprocessed.PointerExited([this](auto&&, PointerEventArgs const& a) { LogInput(L"UnprocessedInput.PointerExited at " + Pos(a) + Fmt(L" (%d hover/move events)", m_unprocessedMoves)); });
        unprocessed.PointerPressed([this](auto&&, PointerEventArgs const& a)
        {
            m_unprocessedMoves = 0;
            auto properties = a.CurrentPoint().Properties();
            LogInput(L"UnprocessedInput.PointerPressed at " + Pos(a) + Fmt(L" (right button=%s, barrel=%s, eraser=%s)",
                B(properties.IsRightButtonPressed()), B(properties.IsBarrelButtonPressed()), B(properties.IsEraser())));
        });
        unprocessed.PointerMoved([this](auto&&, auto&&) { m_unprocessedMoves++; });
        unprocessed.PointerReleased([this](auto&&, PointerEventArgs const& a) { LogInput(L"UnprocessedInput.PointerReleased at " + Pos(a) + Fmt(L" after %d moves", m_unprocessedMoves)); });
        unprocessed.PointerLost([this](auto&&, PointerEventArgs const& a) { LogInput(L"UnprocessedInput.PointerLost at " + Pos(a)); });

        presenter.StrokesCollected([this](auto&&, InkStrokesCollectedEventArgs const& a) { LogInput(Fmt(L"StrokesCollected: %u stroke(s)", a.Strokes().Size())); });
        presenter.StrokesErased([this](auto&&, InkStrokesErasedEventArgs const& a) { LogInput(Fmt(L"StrokesErased: %u stroke(s)", a.Strokes().Size())); });
    }

    void MainWindow::LogInput(std::wstring const& message)
    {
        if (IsOn(LogInputEvents())) { Log(L"Input: " + message); }
    }

    void MainWindow::OnInputDevicesChanged(IInspectable const&, RoutedEventArgs const&)
    {
        auto types = CoreInputDeviceTypes::None;
        if (IsOn(PenInput())) { types |= CoreInputDeviceTypes::Pen; }
        if (IsOn(MouseInput())) { types |= CoreInputDeviceTypes::Mouse; }
        if (IsOn(TouchInput())) { types |= CoreInputDeviceTypes::Touch; }
        InputCanvas().InkPresenter().InputDeviceTypes(types);
        Log(L"Input: InputDeviceTypes=" + DevicesName(InputCanvas().InkPresenter().InputDeviceTypes()) + L". Excluded devices must not ink (touch then scrolls/pans).");
    }

    void MainWindow::OnInputEnabledChanged(IInspectable const&, RoutedEventArgs const&)
    {
        InputCanvas().InkPresenter().IsInputEnabled(IsOn(InputEnabled()));
        Log(Fmt(L"Input: IsInputEnabled=%s. When off, no device inks and input passes to the app.", B(InputCanvas().InkPresenter().IsInputEnabled())));
    }

    void MainWindow::OnInputConfigChanged(IInspectable const&, RoutedEventArgs const&)
    {
        auto config = InputCanvas().InkPresenter().InputConfiguration();
        config.IsPrimaryBarrelButtonInputEnabled(IsOn(BarrelButton()));
        config.IsEraserInputEnabled(IsOn(EraserTip()));
        Log(Fmt(L"Input: IsPrimaryBarrelButtonInputEnabled=%s, IsEraserInputEnabled=%s. Barrel-button drag inks only when on; the eraser tip erases only when on.",
            B(config.IsPrimaryBarrelButtonInputEnabled()), B(config.IsEraserInputEnabled())));
    }

    void MainWindow::OnModeChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (!m_ready) { return; }
        auto config = InputCanvas().InkPresenter().InputProcessingConfiguration();
        config.Mode(static_cast<InkInputProcessingMode>(ModeBox().SelectedIndex()));
        Log(L"Input: Mode=" + std::wstring(ModeName(config.Mode())) + L". None: input goes to UnprocessedInput; Erasing: every device erases.");
    }

    void MainWindow::OnRightDragChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (!m_ready) { return; }
        auto config = InputCanvas().InkPresenter().InputProcessingConfiguration();
        config.RightDragAction(RightDragBox().SelectedIndex() == 1 ? InkInputRightDragAction::AllowProcessing : InkInputRightDragAction::LeaveUnprocessed);
        Log(L"Input: RightDragAction=" + std::wstring(RightDragName(config.RightDragAction())) + L". LeaveUnprocessed: right-drag / barrel-drag goes to UnprocessedInput.");
    }

    void MainWindow::OnHighContrastChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (!m_ready) { return; }
        auto presenter = InputCanvas().InkPresenter();
        presenter.HighContrastAdjustment(static_cast<InkHighContrastAdjustment>(HcBox().SelectedIndex()));
        Log(L"Input: HighContrastAdjustment=" + std::wstring(HighContrastName(presenter.HighContrastAdjustment())) + L". Turn on Windows high contrast to see the ink colour follow it.");
    }

    void MainWindow::OnSetPredefinedConfiguration(IInspectable const&, RoutedEventArgs const&)
    {
        InputCanvas().InkPresenter().SetPredefinedConfiguration(Inking::InkPresenterPredefinedConfiguration::SimpleMultiplePointer);
        Log(L"Input: SetPredefinedConfiguration(SimpleMultiplePointer). Several fingers / pens must now ink at once.");
    }

    void MainWindow::OnClearInput(IInspectable const&, RoutedEventArgs const&)
    {
        InputCanvas().InkPresenter().StrokeContainer().Clear();
    }

    // CoreWetStrokeUpdateSource handlers run on the ink thread and may rewrite the wet points in place.
    void MainWindow::OnFlattenWetChanged(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_wetSource)
        {
            m_wetSource = CoreWetStrokeUpdateSource::Create(InputCanvas().InkPresenter());
        }
        if (IsOn(FlattenWet()))
        {
            auto onStarting = [this](auto&&, WetArgs const& args)
            {
                m_wetEvents++;
                auto points = args.NewInkPoints();
                if (points.Size() > 0)
                {
                    m_wetY = points.GetAt(0).Position().Y;
                }
                Flatten(args);
            };
            auto onContinuing = [this](auto&&, WetArgs const& args)
            {
                m_wetEvents++;
                Flatten(args);
            };
            auto onCompleted = [this](auto&&, WetArgs const& args)
            {
                int count = m_wetEvents.exchange(0);
                uint32_t pointerId = args.PointerId();
                m_dispatcher.TryEnqueue([this, count, pointerId]()
                {
                    Log(Fmt(L"Input: wet stroke done after %d CoreWetStrokeUpdateSource event(s), pointer %u.", count, pointerId));
                });
            };
            m_wetTokens[0] = m_wetSource.WetStrokeStarting(onStarting);
            m_wetTokens[1] = m_wetSource.WetStrokeContinuing(onContinuing);
            m_wetTokens[2] = m_wetSource.WetStrokeStopping(onContinuing);
            m_wetTokens[3] = m_wetSource.WetStrokeCompleted(onCompleted);
            m_wetTokens[4] = m_wetSource.WetStrokeCanceled(onCompleted);
            bool same = Same(m_wetSource, CoreWetStrokeUpdateSource::Create(InputCanvas().InkPresenter()));
            Log(Fmt(L"Input: CoreWetStrokeUpdateSource attached (same instance on re-Create=%s). Strokes must come out horizontal at the pen-down height.", B(same)));
        }
        else
        {
            m_wetSource.WetStrokeStarting(m_wetTokens[0]);
            m_wetSource.WetStrokeContinuing(m_wetTokens[1]);
            m_wetSource.WetStrokeStopping(m_wetTokens[2]);
            m_wetSource.WetStrokeCompleted(m_wetTokens[3]);
            m_wetSource.WetStrokeCanceled(m_wetTokens[4]);
            Log(L"Input: CoreWetStrokeUpdateSource detached.");
        }
    }

    void MainWindow::Flatten(WetArgs const& args)
    {
        auto points = args.NewInkPoints();
        float y = m_wetY;
        for (uint32_t i = 0; i < points.Size(); i++)
        {
            auto p = points.GetAt(i);
            points.SetAt(i, Inking::InkPoint({ p.Position().X, y }, p.Pressure(), p.TiltX(), p.TiltY(), p.Timestamp()));
        }
    }

    // ---- 7. Drawing attributes -------------------------------------------------------------

    Inking::InkDrawingAttributes MainWindow::BuildAttributes()
    {
        static Windows::UI::Color const colors[] = {
            Microsoft::UI::Colors::Black(), Microsoft::UI::Colors::Red(), Microsoft::UI::Colors::Blue(), Microsoft::UI::Colors::Yellow() };
        int kind = AttrKindBox().SelectedIndex();
        auto attributes = kind == 1 ? Inking::InkDrawingAttributes::CreateForPencil() : Inking::InkDrawingAttributes();
        attributes.Color(colors[std::clamp(AttrColorBox().SelectedIndex(), 0, 3)]);
        float size = static_cast<float>(AttrSize().Value());
        attributes.Size({ size, size });
        attributes.IgnorePressure(IsOn(AttrIgnorePressure()));
        attributes.IgnoreTilt(IsOn(AttrIgnoreTilt()));
        attributes.FitToCurve(IsOn(AttrFitToCurve()));
        if (kind == 1)
        {
            attributes.PencilProperties().Opacity(AttrOpacity().Value());
        }
        else
        {
            attributes.PenTip(AttrTipBox().SelectedIndex() == 1 ? Inking::PenTipShape::Rectangle : Inking::PenTipShape::Circle);
            attributes.DrawAsHighlighter(kind == 2);
        }
        return attributes;
    }

    std::wstring MainWindow::Describe(Inking::InkDrawingAttributes const& a)
    {
        auto text = Fmt(L"Kind=%s, Color=", AttributesKindName(a.Kind())) + ColorText(a.Color()) +
            Fmt(L", Size=%.1fx%.1f, PenTip=%s, Highlighter=%s, FitToCurve=%s, IgnorePressure=%s, IgnoreTilt=%s",
                a.Size().Width, a.Size().Height, PenTipName(a.PenTip()), B(a.DrawAsHighlighter()), B(a.FitToCurve()), B(a.IgnorePressure()), B(a.IgnoreTilt()));
        if (a.Kind() == Inking::InkDrawingAttributesKind::Pencil && a.PencilProperties())
        {
            text += Fmt(L", PencilOpacity=%.2f", a.PencilProperties().Opacity());
        }
        return text;
    }

    void MainWindow::OnApplyAttributes(IInspectable const&, RoutedEventArgs const&)
    {
        auto attributes = BuildAttributes();
        AttrCanvas().InkPresenter().UpdateDefaultDrawingAttributes(attributes);
        Log(L"Attributes: UpdateDefaultDrawingAttributes(" + Describe(attributes) + L"). New strokes must use these.");
    }

    void MainWindow::OnReadAttributes(IInspectable const&, RoutedEventArgs const&)
    {
        Log(L"Attributes: CopyDefaultDrawingAttributes => " + Describe(AttrCanvas().InkPresenter().CopyDefaultDrawingAttributes()));
    }

    void MainWindow::OnClearAttr(IInspectable const&, RoutedEventArgs const&)
    {
        AttrCanvas().InkPresenter().StrokeContainer().Clear();
    }

    // ---- 8. Selection, clipboard, stress ----------------------------------------------------

    void MainWindow::SetUpSelectionScenario()
    {
        SelCanvas().InkPresenter().StrokesCollected([this](auto&&, auto&&)
        {
            SelStatus().Text(Fmt(L"%u stroke(s)", SelContainer().GetStrokes().Size()));
        });
        SelCanvas().InkPresenter().StrokesErased([this](auto&&, InkStrokesErasedEventArgs const& a)
        {
            SelStatus().Text(Fmt(L"erased %u", a.Strokes().Size()));
        });
        SelScroll().SizeChanged([this](auto&&, auto&&) { if (m_fitToWindow) { FitCanvasToWindow(); } });
    }

    InkStrokeContainer MainWindow::SelContainer()
    {
        return SelCanvas().InkPresenter().StrokeContainer();
    }

    double MainWindow::NextDouble()
    {
        return std::uniform_real_distribution<double>(0.0, 1.0)(m_random);
    }

    // The ink surface takes pointer input below the XAML layer, so the lasso overlay only sees a drag once
    // ink input is off. Lasso = Mode None + IsInputEnabled false + the overlay.
    void MainWindow::OnLassoToggle(IInspectable const&, RoutedEventArgs const&)
    {
        bool lasso = IsOn(LassoToggle());
        auto presenter = SelCanvas().InkPresenter();
        presenter.InputProcessingConfiguration().Mode(lasso ? InkInputProcessingMode::None : InkInputProcessingMode::Inking);
        presenter.IsInputEnabled(!lasso);
        LassoLayer().Visibility(lasso ? Visibility::Visible : Visibility::Collapsed);
        SelScroll().ZoomMode(lasso ? ZoomMode::Disabled : ZoomMode::Enabled);
        Log(lasso ? L"Selection: lasso on - drag a loop around some ink (strokes must be wholly inside)." : L"Selection: lasso off, inking.");
    }

    void MainWindow::OnLassoPressed(IInspectable const&, PointerArgs const& e)
    {
        auto p = e.GetCurrentPoint(SelHost()).Position();
        m_lassoPoints.clear();
        LassoPath().Points().Clear();
        m_lassoPoints.push_back(p);
        LassoPath().Points().Append(p);
        LassoPath().Visibility(Visibility::Visible);
        m_lassoActive = true;
        LassoLayer().CapturePointer(e.Pointer());
    }

    void MainWindow::OnLassoMoved(IInspectable const&, PointerArgs const& e)
    {
        if (!m_lassoActive) { return; }
        auto p = e.GetCurrentPoint(SelHost()).Position();
        m_lassoPoints.push_back(p);
        LassoPath().Points().Append(p);
    }

    void MainWindow::OnLassoReleased(IInspectable const&, PointerArgs const&)
    {
        if (!m_lassoActive) { return; }
        m_lassoActive = false;
        LassoLayer().ReleasePointerCaptures();
        LassoPath().Visibility(Visibility::Collapsed);
        if (m_lassoPoints.size() < 3) { Log(L"Selection: lasso too short."); return; }
        auto loop = m_lassoPoints;
        loop.push_back(m_lassoPoints[0]);
        ShowSelection(SelContainer().SelectWithPolyLine(loop), L"SelectWithPolyLine (lasso)");
    }

    uint32_t MainWindow::SelectedCount()
    {
        uint32_t n = 0;
        for (auto const& s : SelContainer().GetStrokes())
        {
            if (s.Selected()) { n++; }
        }
        return n;
    }

    void MainWindow::ShowSelection(Rect rect, std::wstring const& what)
    {
        uint32_t count = SelectedCount();
        if (count == 0 || rect.Width <= 0 || rect.Height <= 0)
        {
            SelectionBox().Visibility(Visibility::Collapsed);
            Log(L"Selection: " + what + Fmt(L": nothing selected (%u stroke(s) on the canvas).", SelContainer().GetStrokes().Size()));
            return;
        }
        SelectionBox().Margin({ rect.X, rect.Y, 0, 0 });
        SelectionBox().Width(rect.Width);
        SelectionBox().Height(rect.Height);
        SelectionBox().Visibility(Visibility::Visible);
        Log(L"Selection: " + what + Fmt(L": %u stroke(s), box %.0fx%.0f at (%.0f,%.0f). Selected ink renders with the selection look.",
            count, rect.Width, rect.Height, rect.X, rect.Y));
    }

    std::vector<Point> MainWindow::RectLoop(Rect b, double pad)
    {
        float p = static_cast<float>(pad);
        float l = b.X - p, t = b.Y - p, r = b.X + b.Width + p, bottom = b.Y + b.Height + p;
        return { { l, t }, { r, t }, { r, bottom }, { l, bottom }, { l, t } };
    }

    void MainWindow::OnSelectAll(IInspectable const&, RoutedEventArgs const&)
    {
        auto b = SelContainer().BoundingRect();
        if (b.Width <= 0) { Log(L"Selection: nothing to select."); return; }
        ShowSelection(SelContainer().SelectWithPolyLine(RectLoop(b, 8)), L"select all");
    }

    void MainWindow::OnSelectWithLine(IInspectable const&, RoutedEventArgs const&)
    {
        auto b = SelContainer().BoundingRect();
        if (b.Width <= 0) { Log(L"Selection: nothing to select."); return; }
        float y = b.Y + b.Height / 2;
        ShowSelection(SelContainer().SelectWithLine({ b.X - 10, y }, { b.X + b.Width + 10, y }), L"SelectWithLine across the middle");
    }

    void MainWindow::OnMoveSelected(IInspectable const&, RoutedEventArgs const&)
    {
        if (SelectedCount() == 0) { Log(L"Selection: nothing selected."); return; }
        ShowSelection(SelContainer().MoveSelected({ 20, 20 }), L"MoveSelected(20,20)");
    }

    void MainWindow::OnDeleteSelected(IInspectable const&, RoutedEventArgs const&)
    {
        if (SelectedCount() == 0) { Log(L"Selection: nothing selected."); return; }
        auto rect = SelContainer().DeleteSelected();
        SelectionBox().Visibility(Visibility::Collapsed);
        Log(Fmt(L"Selection: DeleteSelected removed %.0fx%.0f; %u stroke(s) left.", rect.Width, rect.Height, SelContainer().GetStrokes().Size()));
    }

    void MainWindow::OnCopy(IInspectable const&, RoutedEventArgs const&)
    {
        SelContainer().CopySelectedToClipboard();
        Log(Fmt(L"Selection: CopySelectedToClipboard; CanPasteFromClipboard=%s.", B(SelContainer().CanPasteFromClipboard())));
    }

    void MainWindow::OnPaste(IInspectable const&, RoutedEventArgs const&)
    {
        if (!SelContainer().CanPasteFromClipboard()) { Log(L"Selection: the clipboard has no ink."); return; }
        auto rect = SelContainer().PasteFromClipboard({ 100, 100 });
        Log(Fmt(L"Selection: PasteFromClipboard at (100,100) => %.0fx%.0f; %u stroke(s).", rect.Width, rect.Height, SelContainer().GetStrokes().Size()));
    }

    Inking::InkStroke MainWindow::BuildWave(double x, double y, int points)
    {
        Inking::InkStrokeBuilder builder;
        builder.SetDefaultDrawingAttributes(SelCanvas().InkPresenter().CopyDefaultDrawingAttributes());
        std::vector<Point> list;
        for (int p = 0; p < points; p++)
        {
            list.push_back({ static_cast<float>(x + p * 4), static_cast<float>(y + std::sin(p * 0.5) * 20) });
        }
        return builder.CreateStroke(list);
    }

    void MainWindow::OnAddOne(IInspectable const&, RoutedEventArgs const&)
    {
        SelContainer().AddStroke(BuildWave(NextDouble() * 1400 + 50, NextDouble() * 1000 + 50, 40));
        SelStatus().Text(Fmt(L"%u stroke(s)", SelContainer().GetStrokes().Size()));
    }

    void MainWindow::OnStress500(IInspectable const&, RoutedEventArgs const&)
    {
        auto start = std::chrono::steady_clock::now();
        std::vector<Inking::InkStroke> strokes;
        for (int i = 0; i < 500; i++)
        {
            strokes.push_back(BuildWave(NextDouble() * 1400 + 50, NextDouble() * 1000 + 50, 24));
        }
        SelContainer().AddStrokes(strokes);
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        Log(Fmt(L"Selection: AddStrokes(500) in %lld ms; %u stroke(s). Pan/zoom must stay smooth.", static_cast<long long>(ms), SelContainer().GetStrokes().Size()));
    }

    void MainWindow::OnGetById(IInspectable const&, RoutedEventArgs const&)
    {
        auto strokes = SelContainer().GetStrokes();
        if (strokes.Size() == 0) { Log(L"Selection: no strokes."); return; }
        uint32_t id = strokes.GetAt(strokes.Size() - 1).Id();
        auto found = SelContainer().GetStrokeById(id);
        Log(Fmt(L"Selection: GetStrokeById(%u) => %s", id, found ? L"found" : L"null (BUG)"));
    }

    void MainWindow::OnClearSel(IInspectable const&, RoutedEventArgs const&)
    {
        SelContainer().Clear();
        SelectionBox().Visibility(Visibility::Collapsed);
        SelStatus().Text(L"cleared");
    }

    void MainWindow::OnCanvasSizeChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (!m_ready) { return; }
        switch (SizeBox().SelectedIndex())
        {
        // InkCanvas has no intrinsic size, so NaN would collapse it to 0x0; size it to the viewport instead.
        case 0: m_fitToWindow = true; FitCanvasToWindow(); break;
        case 2: m_fitToWindow = false; SelCanvas().Width(4000); SelCanvas().Height(3000); break;
        default: m_fitToWindow = false; SelCanvas().Width(1600); SelCanvas().Height(1200); break;
        }
        Log(Fmt(L"Selection: canvas %.0fx%.0f. Ink must stay under the pen when scrolled and zoomed.", SelCanvas().Width(), SelCanvas().Height()));
    }

    void MainWindow::FitCanvasToWindow()
    {
        if (SelScroll().ViewportWidth() > 0) { SelCanvas().Width(SelScroll().ViewportWidth()); }
        if (SelScroll().ViewportHeight() > 0) { SelCanvas().Height(SelScroll().ViewportHeight()); }
    }

    // ---- 9. Two surfaces --------------------------------------------------------------------

    void MainWindow::SetUpSurfacesScenario()
    {
        ScrollA().ViewChanged([this](auto&&, ScrollViewerViewChangedEventArgs const& e)
        {
            if (!e.IsIntermediate())
            {
                Log(Fmt(L"Surfaces: A zoom %.2fx, offset (%.0f,%.0f)", ScrollA().ZoomFactor(), ScrollA().HorizontalOffset(), ScrollA().VerticalOffset()));
            }
        });
        ScrollB().ViewChanged([this](auto&&, ScrollViewerViewChangedEventArgs const& e)
        {
            if (!e.IsIntermediate())
            {
                Log(Fmt(L"Surfaces: B zoom %.2fx, offset (%.0f,%.0f)", ScrollB().ZoomFactor(), ScrollB().HorizontalOffset(), ScrollB().VerticalOffset()));
            }
        });
    }

    void MainWindow::OnOverlayChanged(IInspectable const&, RoutedEventArgs const&)
    {
        SurfaceToolbarB().Visibility(IsOn(OverlayToolbar()) ? Visibility::Visible : Visibility::Collapsed);
    }

    // ActivateCustomDrying is one-way and must happen before the presenter gets input.
    void MainWindow::OnCustomDryBChanged(IInspectable const&, RoutedEventArgs const&)
    {
        if (m_synchronizerB)
        {
            CustomDryB().IsChecked(true);
            Log(L"Surfaces: custom drying on B cannot be turned off; restart the app.");
            return;
        }
        try
        {
            m_synchronizerB = SurfaceB().InkPresenter().ActivateCustomDrying();
            SurfaceB().InkPresenter().StrokesCollected([this](auto&&, auto&&)
            {
                for (auto const& stroke : m_synchronizerB.BeginDry())
                {
                    XamlPolyline line;
                    line.Stroke(SolidColorBrush(stroke.DrawingAttributes().Color()));
                    line.StrokeThickness(stroke.DrawingAttributes().Size().Width);
                    line.StrokeLineJoin(PenLineJoin::Round);
                    for (auto const& p : stroke.GetInkPoints())
                    {
                        line.Points().Append(p.Position());
                    }
                    DryLayerB().Children().Append(line);
                }
                m_synchronizerB.EndDry();
            });
            Log(L"Surfaces: custom drying on B; dry ink is now XAML under the scroll/zoom transform.");
        }
        catch (hresult_error const& ex)
        {
            CustomDryB().IsChecked(false);
            Log(Fmt(L"Surfaces: ActivateCustomDrying on B threw 0x%08X ", static_cast<uint32_t>(ex.code())) + std::wstring(ex.message()) +
                L" (expected once B has taken input).");
        }
    }

    void MainWindow::OnClearSurfaces(IInspectable const&, RoutedEventArgs const&)
    {
        SurfaceA().InkPresenter().StrokeContainer().Clear();
        if (!m_synchronizerB) { SurfaceB().InkPresenter().StrokeContainer().Clear(); }
        DryLayerB().Children().Clear();
    }

    // ---- 10. Accessibility report ----------------------------------------------------------

    namespace
    {
        std::wstring Patterns(AutomationPeer const& peer)
        {
            std::wstring found;
            for (int i = 0; i < static_cast<int>(std::size(PatternNames)); i++)
            {
                try
                {
                    if (peer.GetPattern(static_cast<PatternInterface>(i)))
                    {
                        found += (found.empty() ? L"" : L",") + std::wstring(PatternNames[i]);
                    }
                }
                catch (...)
                {
                }
            }
            return found.empty() ? L"(none)" : found;
        }

        std::wstring Trim(std::wstring const& value, size_t max)
        {
            if (value.empty()) { return L"(unnamed)"; }
            return value.size() <= max ? value : value.substr(0, max - 1) + L"\u2026";
        }
    }

    std::vector<FrameworkElement> MainWindow::A11yElements()
    {
        std::vector<FrameworkElement> elements;
        if (m_toolbar) { elements.push_back(m_toolbar); }
        for (FrameworkElement const& e : std::initializer_list<FrameworkElement>{
                 ToolCanvasA(), ToolCanvasB(), SurfaceToolbarA(), SurfaceA(), ScrollA(), SurfaceToolbarB(), SurfaceB(), ScrollB(),
                 OverlayToolbar(), CustomDryB(), DryCanvas(), InputCanvas(), AttrCanvas(), SelCanvas(), RunReportButton(), A11yStatus() })
        {
            elements.push_back(e);
        }
        return elements;
    }

    MainWindow::A11yResult MainWindow::BuildA11yReport()
    {
        A11yResult result;
        auto& report = result.Report;
        report += L"InkLab accessibility report (" + g_engineInUse + L" compositor)\n";
        report += L"element                    type        name                                 rect                      offscreen  focusable  patterns\n";
        report += std::wstring(150, L'-') + L"\n";
        for (auto const& element : A11yElements())
        {
            std::wstring id{ AutomationProperties::GetAutomationId(element) };
            if (id.empty()) { id = element.Name().empty() ? ShortClassName(element) : std::wstring(element.Name()); }
            // Creating a peer for an element that was never loaded can crash; skip it.
            if (!element.IsLoaded())
            {
                report += Fmt(L"%-26s (not loaded; open its tab and run the report again)\n", id.c_str());
                continue;
            }
            auto peer = FrameworkElementAutomationPeer::FromElement(element);
            if (!peer) { peer = FrameworkElementAutomationPeer::CreatePeerForElement(element); }
            if (!peer)
            {
                report += Fmt(L"%-26s (no peer)\n", id.c_str());
                result.Problems++;
                continue;
            }
            result.Peers++;
            auto rect = peer.GetBoundingRectangle();
            bool emptyRect = rect.Width <= 0 || rect.Height <= 0 || std::isinf(rect.Width) || std::isinf(rect.Height);
            bool offscreen = peer.IsOffscreen();
            std::wstring rectText = emptyRect ? L"EMPTY" : Fmt(L"%d,%d %dx%d", static_cast<int>(rect.X), static_cast<int>(rect.Y), static_cast<int>(rect.Width), static_cast<int>(rect.Height));
            report += Fmt(L"%-26s %-11s %-36s %-25s %-10s %-10s ", id.c_str(), ControlTypeName(peer.GetAutomationControlType()).c_str(),
                Trim(std::wstring(peer.GetName()), 36).c_str(), rectText.c_str(), B(offscreen), B(peer.IsKeyboardFocusable())) + Patterns(peer) + L"\n";
            if (element.Visibility() == Visibility::Visible && (emptyRect || offscreen)) { result.Problems++; }
        }
        if (m_toolbar)
        {
            for (auto const& child : m_toolbar.Children())
            {
                auto fe = child.try_as<FrameworkElement>();
                if (!fe) { continue; }
                auto peer = FrameworkElementAutomationPeer::CreatePeerForElement(fe);
                if (peer && peer.GetName().empty())
                {
                    report += L"  toolbar child " + ShortClassName(fe) + L" has no accessible name\n";
                    result.Problems++;
                }
            }
        }
        report += L"\n";
        report += result.Problems == 0 ? L"No loaded, visible element reported a problem.\n"
                                       : Fmt(L"%d problem(s): unnamed, empty rectangle or offscreen while visible.\n", result.Problems);
        return result;
    }

    void MainWindow::OnRunA11yReport(IInspectable const&, RoutedEventArgs const&)
    {
        auto result = BuildA11yReport();
        ReportText().Text(result.Report);
        std::wstring path = ExeDir() + L"a11y-report.txt";
        if (!WriteAllText(path, result.Report)) { path = L"(could not write file)"; }
        // A11yStatus is a polite live region, so Narrator announces this.
        A11yStatus().Text(Fmt(L"Accessibility report complete. %d problem(s) found. Saved to ", result.Problems) + path);
    }
}
