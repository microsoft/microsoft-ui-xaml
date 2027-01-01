// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

// Scenario 11: UWP API parity. INK_CONTAINER_PARITY gates P1-P7, INK_STENCIL_PARITY gates P8-P9 and P11-P13;
// with a define off the check reports "SKIP: not available in this build".

#include "pch.h"
#include "MainWindow.xaml.h"
#include "Helpers.h"

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Windows::Foundation;
using namespace Windows::Storage::Streams;
using namespace InkLabHelpers;
namespace Inking = Windows::UI::Input::Inking;

namespace winrt::InkLabCpp::implementation
{
    namespace
    {
        Inking::InkStroke MakeStroke(InkPresenter const& presenter, float y)
        {
            Inking::InkStrokeBuilder builder;
            builder.SetDefaultDrawingAttributes(presenter.CopyDefaultDrawingAttributes());
            std::vector<Point> points{ { 20, y }, { 160, y + 10 } };
            return builder.CreateStroke(points);
        }

        [[maybe_unused]] wchar_t const* KindName(Inking::InkPresenterStencilKind kind)
        {
            switch (kind)
            {
            case Inking::InkPresenterStencilKind::Ruler: return L"Ruler";
            case Inking::InkPresenterStencilKind::Protractor: return L"Protractor";
            default: return L"Other";
            }
        }
    }

    void MainWindow::SetUpParityScenario()
    {
        UseParityTabTargets();
        ParityToolbar().TargetInkCanvas(ParityCanvasA());
        HookParityToolbar(ParityToolbar());
    }

    void MainWindow::UseParityTabTargets()
    {
        m_pA = ParityCanvasA();
        m_pB = ParityCanvasB();
        m_pToolbar = ParityToolbar();
        m_pRulerButton = ParityRulerToggle();
    }

    void MainWindow::HookParityToolbar([[maybe_unused]] InkToolbar const& toolbar)
    {
#ifdef INK_STENCIL_PARITY
        // Hooked in code (not XAML) so the same MainWindow.xaml compiles against main's API.
        toolbar.IsRulerButtonCheckedChanged({ this, &MainWindow::OnParityRulerButtonCheckedChanged });
#endif
    }

    winrt::fire_and_forget MainWindow::OnRunAllParity(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        co_await RunAllParity();
        Log(L"Parity: all checks ran.");
    }

    IAsyncAction MainWindow::RunAllParity()
    {
        auto strong = get_strong();
        co_await ParitySaveProgress();
        co_await ParityLoadProgress();
        co_await ParityStandalone();
        co_await ParityRecognition();
        co_await ParityAssign();
        co_await ParityShare();
        co_await ParityHaptics();
        co_await ParityRuler();
        co_await ParityProtractor();
        co_await ParityStencilTypes();
        co_await ParityRulerButton();
        co_await ParityStencilArgs();
        co_await ParityRetarget();
        co_await ParityHighContrast();
    }

#ifdef INK_CONTAINER_PARITY
    // P1: InkStrokeContainer.SaveAsync returns IAsyncOperationWithProgress<uint32_t, uint32_t> (bytes written).
    IAsyncAction MainWindow::ParitySaveProgress()
    {
        auto strong = get_strong();
        try
        {
            auto container = m_pA.InkPresenter().StrokeContainer();
            if (container.GetStrokes().Size() == 0)
            {
                container.AddStroke(MakeStroke(m_pA.InkPresenter(), 30));
            }
            InMemoryRandomAccessStream stream;
            auto operation = container.SaveAsync(stream);
            auto lastProgress = std::make_shared<std::atomic<uint32_t>>(0u);
            operation.Progress([lastProgress](auto&&, uint32_t p) { lastProgress->store(p); });
            uint32_t written = co_await operation;
            Verdict(L"P1", written > 0 && written == stream.Size(),
                Fmt(L"SaveAsync result=%u bytes, stream=%llu, last progress=%u", written, stream.Size(), lastProgress->load()));
        }
        catch (...) { Threw(L"P1"); }
    }

    // P2: LoadAsync returns IAsyncActionWithProgress<uint64_t> and replaces the strokes.
    IAsyncAction MainWindow::ParityLoadProgress()
    {
        auto strong = get_strong();
        try
        {
            auto presenter = m_pA.InkPresenter();
            auto container = presenter.StrokeContainer();
            container.Clear();
            container.AddStroke(MakeStroke(presenter, 30));
            container.AddStroke(MakeStroke(presenter, 60));
            InMemoryRandomAccessStream stream;
            co_await container.SaveAsync(stream);
            container.AddStroke(MakeStroke(presenter, 90));
            auto operation = container.LoadAsync(stream.GetInputStreamAt(0));
            auto lastProgress = std::make_shared<std::atomic<uint64_t>>(0ull);
            operation.Progress([lastProgress](auto&&, uint64_t p) { lastProgress->store(p); });
            co_await operation;
            uint32_t count = container.GetStrokes().Size();
            Verdict(L"P2", count == 2, Fmt(L"LoadAsync (with progress) => %u strokes (expected 2), last progress=%llu", count, lastProgress->load()));
        }
        catch (...) { Threw(L"P2"); }
    }

    // P3: InkStrokeContainer{} works stand-alone, before it is attached to any presenter.
    IAsyncAction MainWindow::ParityStandalone()
    {
        auto strong = get_strong();
        try
        {
            InkStrokeContainer container;
            container.AddStroke(MakeStroke(m_pA.InkPresenter(), 30));
            container.AddStroke(MakeStroke(m_pA.InkPresenter(), 60));
            InMemoryRandomAccessStream stream;
            uint32_t written = co_await container.SaveAsync(stream);
            auto bounds = container.BoundingRect();
            uint32_t count = container.GetStrokes().Size();
            Verdict(L"P3", count == 2 && written > 0,
                Fmt(L"stand-alone: %u strokes, saved %u bytes, bounds %.0fx%.0f", count, written, bounds.Width, bounds.Height));
        }
        catch (...) { Threw(L"P3"); }
    }

    // P4: GetRecognitionResults / UpdateRecognitionResults are present (UWP returns null until recognition runs).
    IAsyncAction MainWindow::ParityRecognition()
    {
        auto strong = get_strong();
        try
        {
            auto container = m_pA.InkPresenter().StrokeContainer();
            auto results = container.GetRecognitionResults();
            container.UpdateRecognitionResults(results ? results : single_threaded_vector<Inking::InkRecognitionResult>().GetView());
            auto after = container.GetRecognitionResults();
            Verdict(L"P4", true, L"GetRecognitionResults => " + (results ? std::to_wstring(results.Size()) : std::wstring(L"null")) +
                L"; UpdateRecognitionResults accepted; now " + (after ? std::to_wstring(after.Size()) : std::wstring(L"null")));
        }
        catch (...) { Threw(L"P4"); }
        co_return;
    }

    // P5: InkPresenter.StrokeContainer is settable; assigning a stand-alone container replaces the strokes.
    IAsyncAction MainWindow::ParityAssign()
    {
        auto strong = get_strong();
        try
        {
            auto presenter = m_pA.InkPresenter();
            InkStrokeContainer replacement;
            for (int i = 0; i < 3; i++)
            {
                replacement.AddStroke(MakeStroke(presenter, 30.0f + 30.0f * i));
            }
            presenter.StrokeContainer(replacement);
            bool same = Same(presenter.StrokeContainer(), replacement);
            uint32_t count = presenter.StrokeContainer().GetStrokes().Size();
            presenter.StrokeContainer().AddStroke(MakeStroke(presenter, 150));
            uint32_t viaOriginal = replacement.GetStrokes().Size();
            Verdict(L"P5", same && count == 3 && viaOriginal == 4,
                Fmt(L"getter returns assigned object=%s, strokes=%u (expected 3), add via presenter seen by container=%u (expected 4)", B(same), count, viaOriginal));
        }
        catch (...) { Threw(L"P5"); }
        co_return;
    }

    // P6: assigning one presenter's container to another shares the strokes (same ink thread).
    IAsyncAction MainWindow::ParityShare()
    {
        auto strong = get_strong();
        try
        {
            auto a = m_pA.InkPresenter();
            auto b = m_pB.InkPresenter();
            b.StrokeContainer(a.StrokeContainer());
            uint32_t before = b.StrokeContainer().GetStrokes().Size();
            a.StrokeContainer().AddStroke(MakeStroke(a, 180));
            uint32_t afterB = b.StrokeContainer().GetStrokes().Size();
            Verdict(L"P6", afterB == before + 1,
                Fmt(L"B shares A's container: stroke added on A is visible on B (%u -> %u); both canvases should render it", before, afterB));
            b.StrokeContainer(InkStrokeContainer{});
        }
        catch (...) { Threw(L"P6"); }
        co_return;
    }

    // P7: InkInputConfiguration.IsPenHapticFeedbackEnabled round-trips (OS no-op before IInkInputConfiguration2).
    IAsyncAction MainWindow::ParityHaptics()
    {
        auto strong = get_strong();
        try
        {
            auto config = m_pA.InkPresenter().InputConfiguration();
            bool initial = config.IsPenHapticFeedbackEnabled();
            config.IsPenHapticFeedbackEnabled(!initial);
            bool flipped = config.IsPenHapticFeedbackEnabled();
            config.IsPenHapticFeedbackEnabled(initial);
            bool restored = config.IsPenHapticFeedbackEnabled();
            Verdict(L"P7", initial && flipped == !initial && restored == initial,
                Fmt(L"default=%s (UWP default true), toggled=%s, restored=%s. Feel the pen with a haptic pen.", B(initial), B(flipped), B(restored)));
        }
        catch (...) { Threw(L"P7"); }
        co_return;
    }
#else
    // Main API: SaveAsync is IAsyncAction - no byte count and no progress.
    IAsyncAction MainWindow::ParitySaveProgress()
    {
        auto strong = get_strong();
        try
        {
            auto container = m_pA.InkPresenter().StrokeContainer();
            if (container.GetStrokes().Size() == 0)
            {
                container.AddStroke(MakeStroke(m_pA.InkPresenter(), 30));
            }
            InMemoryRandomAccessStream stream;
            co_await container.SaveAsync(stream);
            NotAvailable(L"P1", Fmt(L"SaveAsync returns IAsyncAction: no result and no progress (UWP: IAsyncOperationWithProgress<uint,uint>). stream=%llu bytes", stream.Size()));
        }
        catch (...) { Threw(L"P1"); }
    }

    // Main API: LoadAsync is IAsyncAction - no progress; stroke replacement is still checked.
    IAsyncAction MainWindow::ParityLoadProgress()
    {
        auto strong = get_strong();
        try
        {
            auto presenter = m_pA.InkPresenter();
            auto container = presenter.StrokeContainer();
            container.Clear();
            container.AddStroke(MakeStroke(presenter, 30));
            container.AddStroke(MakeStroke(presenter, 60));
            InMemoryRandomAccessStream stream;
            co_await container.SaveAsync(stream);
            container.AddStroke(MakeStroke(presenter, 90));
            co_await container.LoadAsync(stream.GetInputStreamAt(0));
            uint32_t count = container.GetStrokes().Size();
            if (count != 2)
            {
                Verdict(L"P2", false, Fmt(L"LoadAsync appended instead of replacing: %u strokes (expected 2)", count));
            }
            else
            {
                NotAvailable(L"P2", L"LoadAsync returns IAsyncAction: no progress (UWP: IAsyncActionWithProgress<ulong>). Load replaced the strokes correctly (2).");
            }
        }
        catch (...) { Threw(L"P2"); }
    }

    IAsyncAction MainWindow::ParityStandalone() { NotAvailable(L"P3", L"InkStrokeContainer has no public constructor; 'InkStrokeContainer{}' does not compile."); co_return; }
    IAsyncAction MainWindow::ParityRecognition() { NotAvailable(L"P4", L"InkStrokeContainer.GetRecognitionResults / UpdateRecognitionResults do not exist."); co_return; }
    IAsyncAction MainWindow::ParityAssign() { NotAvailable(L"P5", L"InkPresenter.StrokeContainer is read-only; a container cannot be assigned."); co_return; }
    IAsyncAction MainWindow::ParityShare() { NotAvailable(L"P6", L"InkPresenter.StrokeContainer is read-only; two presenters cannot share strokes."); co_return; }
    IAsyncAction MainWindow::ParityHaptics() { NotAvailable(L"P7", L"InkInputConfiguration.IsPenHapticFeedbackEnabled does not exist."); co_return; }
#endif

#ifdef INK_STENCIL_PARITY
    // P8: InkPresenterRuler{ presenter } with UWP properties; Kind comes from IInkPresenterStencil.
    IAsyncAction MainWindow::ParityRuler()
    {
        auto strong = get_strong();
        try
        {
            InkPresenterRuler ruler{ m_pB.InkPresenter() };
            ruler.Length(400);
            ruler.Width(140); // OS minimum is 120 (UWP throws E_INVALIDARG below it)
            ruler.AreTickMarksVisible(true);
            ruler.IsCompassVisible(false);
            ruler.ForegroundColor(Microsoft::UI::Colors::DarkBlue());
            ruler.Transform(Windows::Foundation::Numerics::make_float3x2_translation(20.0f, 40.0f));
            ruler.IsVisible(true);
            IInkPresenterStencil stencil = ruler;
            bool ok = stencil.Kind() == Inking::InkPresenterStencilKind::Ruler && ruler.IsVisible() && std::abs(ruler.Length() - 400) < 0.5;
            Verdict(L"P8", ok, Fmt(L"Kind=%s, IsVisible=%s, Length=%.0f, Width=%.0f, Transform.M31=%.0f. A ruler should be visible on canvas B.",
                KindName(stencil.Kind()), B(ruler.IsVisible()), ruler.Length(), ruler.Width(), ruler.Transform().m31));
        }
        catch (...) { Threw(L"P8"); }
        co_return;
    }

    // P9: InkPresenterProtractor{ presenter }.
    IAsyncAction MainWindow::ParityProtractor()
    {
        auto strong = get_strong();
        try
        {
            InkPresenterProtractor protractor{ m_pB.InkPresenter() };
            protractor.Radius(120);
            protractor.AreRaysVisible(true);
            protractor.IsAngleReadoutVisible(true);
            protractor.AccentColor(Microsoft::UI::Colors::OrangeRed());
            protractor.IsVisible(true);
            bool ok = protractor.Kind() == Inking::InkPresenterStencilKind::Protractor && std::abs(protractor.Radius() - 120) < 0.5;
            Verdict(L"P9", ok, Fmt(L"Kind=%s, Radius=%.0f, IsVisible=%s. Protractor should be visible on canvas B.",
                KindName(protractor.Kind()), protractor.Radius(), B(protractor.IsVisible())));
            protractor.IsVisible(false);
            InkPresenterRuler{ m_pB.InkPresenter() }.IsVisible(false);
        }
        catch (...) { Threw(L"P9"); }
        co_return;
    }
#else
    IAsyncAction MainWindow::ParityRuler() { NotAvailable(L"P8", L"No InkPresenterRuler(InkPresenter) constructor: the app cannot create/show a ruler (the OS type needs a Windows.UI.Input.Inking.InkPresenter, which WinUI does not expose)."); co_return; }
    IAsyncAction MainWindow::ParityProtractor() { NotAvailable(L"P9", L"No InkPresenterProtractor(InkPresenter) constructor: the app cannot create/show a protractor."); co_return; }
#endif

    // P10: InkToolbarStencilButton.Ruler/Protractor are the WinUI mirror types and track the shown stencil.
    IAsyncAction MainWindow::ParityStencilTypes()
    {
        auto strong = get_strong();
        try
        {
            auto stencilButton = m_pToolbar.GetMenuButton(InkToolbarMenuKind::Stencil).as<InkToolbarStencilButton>();
            stencilButton.SelectedStencil(InkToolbarStencilKind::Ruler);
            m_pToolbar.IsStencilButtonChecked(true);
            co_await Wait(200);
            auto ruler = stencilButton.Ruler(); // main: Windows.UI.Input.Inking.InkPresenterRuler
            bool visible = ruler && ruler.IsVisible();
            m_pToolbar.IsStencilButtonChecked(false);
            co_await Wait(200);
            Verdict(L"P10", ruler && visible, L"StencilButton.Ruler type=" + (ruler ? std::wstring(get_class_name(ruler)) : std::wstring(L"null")) +
                Fmt(L", IsVisible while checked=%s", B(visible)));
        }
        catch (...) { Threw(L"P10"); }
    }

#ifdef INK_STENCIL_PARITY
    void MainWindow::OnParityRulerButtonCheckedChanged(InkToolbar const& sender, IInspectable const&)
    {
        m_rulerButtonEvents++;
        Log(Fmt(L"P11: IsRulerButtonCheckedChanged fired (IsRulerButtonChecked=%s).", B(sender.IsRulerButtonChecked())));
    }

    // P11: InkToolbar.IsRulerButtonCheckedChanged fires and InkToolbarRulerButton.Ruler is populated.
    IAsyncAction MainWindow::ParityRulerButton()
    {
        auto strong = get_strong();
        try
        {
            int before = m_rulerButtonEvents;
            m_pToolbar.IsRulerButtonChecked(true);
            co_await Wait(200);
            auto ruler = m_pRulerButton.Ruler();
            bool visible = ruler && ruler.IsVisible();
            m_pToolbar.IsRulerButtonChecked(false);
            co_await Wait(200);
            int events = m_rulerButtonEvents - before;
            Verdict(L"P11", events == 2 && ruler && visible, Fmt(L"events=%d (expected 2), RulerButton.Ruler=%s, IsVisible while checked=%s",
                events, ruler ? L"set" : L"null", B(visible)));
        }
        catch (...) { Threw(L"P11"); }
    }

    // P12: InkToolbarIsStencilButtonCheckedChangedEventArgs is constructible (UWP has a public ctor).
    IAsyncAction MainWindow::ParityStencilArgs()
    {
        auto strong = get_strong();
        try
        {
            InkToolbarIsStencilButtonCheckedChangedEventArgs args;
            Verdict(L"P12", !args.StencilButton(), Fmt(L"constructed: StencilButton=%s, StencilKind=%s",
                args.StencilButton() ? L"set" : L"null", StencilKindName(args.StencilKind())));
        }
        catch (...) { Threw(L"P12"); }
        co_return;
    }

    // P13: a stencil the app shows on a presenter is reflected by the toolbar when it is (re)targeted.
    IAsyncAction MainWindow::ParityRetarget()
    {
        auto strong = get_strong();
        try
        {
            InkPresenterRuler ruler{ m_pB.InkPresenter() };
            ruler.IsVisible(true);
            m_pToolbar.TargetInkCanvas(m_pB);
            co_await Wait(200);
            bool checkedOnB = m_pToolbar.IsStencilButtonChecked();
            ruler.IsVisible(false);
            m_pToolbar.TargetInkCanvas(m_pA);
            co_await Wait(200);
            bool checkedOnA = m_pToolbar.IsStencilButtonChecked();
            Verdict(L"P13", checkedOnB && !checkedOnA,
                Fmt(L"stencil button checked on B (ruler shown by app)=%s (expected True), on A=%s (expected False)", B(checkedOnB), B(checkedOnA)));
        }
        catch (...) { Threw(L"P13"); }
    }
#else
    // Main API: no IsRulerButtonCheckedChanged event and no InkToolbarRulerButton.Ruler.
    IAsyncAction MainWindow::ParityRulerButton()
    {
        auto strong = get_strong();
        try
        {
            m_pToolbar.IsRulerButtonChecked(true);
            co_await Wait(200);
            bool isChecked = m_pToolbar.IsRulerButtonChecked();
            m_pToolbar.IsRulerButtonChecked(false);
            co_await Wait(200);
            NotAvailable(L"P11", Fmt(L"InkToolbar.IsRulerButtonCheckedChanged and InkToolbarRulerButton.Ruler do not exist (IsRulerButtonChecked toggles: %s); the app cannot observe or reach the ruler.", B(isChecked)));
        }
        catch (...) { Threw(L"P11"); }
    }

    IAsyncAction MainWindow::ParityStencilArgs() { NotAvailable(L"P12", L"InkToolbarIsStencilButtonCheckedChangedEventArgs has no public constructor."); co_return; }
    IAsyncAction MainWindow::ParityRetarget() { NotAvailable(L"P13", L"The app cannot show a stencil on a presenter (no InkPresenterRuler ctor), so toolbar retarget sync cannot be exercised."); co_return; }
#endif

    // P14: the toolbar re-palettes its pens when Windows high contrast changes (manual).
    IAsyncAction MainWindow::ParityHighContrast()
    {
        auto strong = get_strong();
        try
        {
            bool hc = Windows::UI::ViewManagement::AccessibilitySettings().HighContrast();
            std::wstring color = L"(none)";
            if (auto pen = m_pToolbar.GetToolButton(InkToolbarTool::BallpointPen).try_as<InkToolbarPenButton>())
            {
                if (auto brush = pen.SelectedBrush().try_as<SolidColorBrush>())
                {
                    color = ColorText(brush.Color());
                }
            }
            Report(L"P14", L"INFO", Fmt(L"manual: HighContrast=%s; ballpoint brush=", B(hc)) + color +
                L". Toggle Windows high contrast (Left Alt+Left Shift+PrtScn) and press P14 again: the palette and brush must change without re-creating the toolbar.");
        }
        catch (...) { Threw(L"P14"); }
        co_return;
    }
}
