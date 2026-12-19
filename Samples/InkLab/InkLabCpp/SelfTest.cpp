// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

// --selftest: exercises the ink APIs on canvases and toolbars it creates itself, writes one PASS / FAIL / SKIP / INFO
// line per check to the log (default %TEMP%\InkLab\<exe>-<engine>-selftest.log) and exits with the FAIL count.
// Pointer input is not synthesized; Run-Smoke.ps1 -Draw covers real input. Mirrors InkLab\SelfTest.cs.

#include "pch.h"
#include "MainWindow.xaml.h"
#include "CalligraphyPen.h"
#include "Helpers.h"

#pragma comment(lib, "version.lib")

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Automation;
using namespace Microsoft::UI::Xaml::Automation::Peers;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Windows::Foundation;
using namespace Windows::Storage::Streams;
using namespace InkLabHelpers;
namespace Inking = Windows::UI::Input::Inking;
using Windows::UI::Core::CoreInputDeviceTypes;
using Windows::UI::Core::PointerEventArgs;
using XamlWindow = Microsoft::UI::Xaml::Window;

namespace winrt::InkLabCpp::implementation
{
    namespace
    {
        std::wstring ModuleInfo(wchar_t const* name)
        {
            HMODULE module = GetModuleHandleW(name);
            if (!module)
            {
                return std::wstring(name) + L" not loaded";
            }
            wchar_t path[MAX_PATH]{};
            GetModuleFileNameW(module, path, MAX_PATH);
            std::wstring version = L"?";
            DWORD handle = 0;
            DWORD size = GetFileVersionInfoSizeW(path, &handle);
            if (size)
            {
                std::vector<uint8_t> data(size);
                VS_FIXEDFILEINFO* info = nullptr;
                UINT length = 0;
                if (GetFileVersionInfoW(path, 0, size, data.data()) && VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) && info)
                {
                    version = Fmt(L"%u.%u.%u.%u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS), HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
                }
            }
            std::wstring written;
            WIN32_FILE_ATTRIBUTE_DATA attributes{};
            if (GetFileAttributesExW(path, GetFileExInfoStandard, &attributes))
            {
                FILETIME local{};
                SYSTEMTIME time{};
                FileTimeToLocalFileTime(&attributes.ftLastWriteTime, &local);
                FileTimeToSystemTime(&local, &time);
                written = Fmt(L", %04u-%02u-%02u %02u:%02u", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute);
            }
            return std::wstring(path) + L" (" + version + written + L")";
        }

        uint32_t CountSelected(InkStrokeContainer const& container)
        {
            uint32_t count = 0;
            for (auto const& stroke : container.GetStrokes())
            {
                count += stroke.Selected() ? 1 : 0;
            }
            return count;
        }

        bool IsShown(auto const& stencil)
        {
            return stencil && stencil.IsVisible();
        }

        std::wstring PeerType(AutomationPeer const& peer)
        {
            return peer ? ControlTypeName(peer.GetAutomationControlType()) : std::wstring(L"null");
        }
    }

    void MainWindow::SelfTestRecord(wchar_t const* status, std::wstring const& line)
    {
        if (!m_selfTestRunning)
        {
            return;
        }
        std::wstring s{ status };
        if (s == L"PASS") { m_pass++; }
        else if (s == L"FAIL") { m_fail++; }
        else if (s == L"SKIP") { m_skip++; }
        if (m_selfTestFile)
        {
            fwprintf(m_selfTestFile, L"%s\n", line.c_str());
            fflush(m_selfTestFile);
        }
    }

    InkToolbar MainWindow::NewSelfTestToolbar(InkToolbarInitialControls controls)
    {
        InkToolbar toolbar;
        toolbar.InitialControls(controls);
        SelfTestToolbarHost().Children().Append(toolbar);
        return toolbar;
    }

    IAsyncAction MainWindow::RunSelfTestAsync(bool exitWhenDone)
    {
        auto strong = get_strong();
        if (m_selfTestRunning)
        {
            co_return;
        }
        std::wstring path = g_selfTestLogPath.empty() ? TempFolder() + ExeName() + L"-" + g_engineInUse + L"-selftest.log" : g_selfTestLogPath;
        m_pass = m_fail = m_skip = 0;
        if (_wfopen_s(&m_selfTestFile, path.c_str(), L"w, ccs=UTF-8") != 0)
        {
            m_selfTestFile = nullptr;
            Log(L"Self-test: cannot write " + path);
        }
        m_selfTestRunning = true;
        SelfTestButton().IsEnabled(false);
        SelfTestHost().Visibility(Visibility::Visible);
        try
        {
            co_await RunSelfTestChecksAsync();
        }
        catch (...)
        {
            Threw(L"SELFTEST", L"aborted:");
        }
        std::wstring summary = Fmt(L"SUMMARY pass=%d fail=%d skip=%d", m_pass, m_fail, m_skip);
        Log(summary);
        if (m_selfTestFile)
        {
            fwprintf(m_selfTestFile, L"%s\n", summary.c_str());
            fclose(m_selfTestFile);
            m_selfTestFile = nullptr;
        }
        m_selfTestRunning = false;
        SelfTestHost().Visibility(Visibility::Collapsed);
        SelfTestToolbarHost().Children().Clear();
        SelfTestHostA().Child(nullptr);
        SelfTestHostB().Child(nullptr);
        UseParityTabTargets();
        SelfTestButton().IsEnabled(true);
        Log(L"Self-test log: " + path);
        if (exitWhenDone)
        {
            ExitProcess(static_cast<UINT>(m_fail));
        }
    }

    IAsyncAction MainWindow::RunSelfTestChecksAsync()
    {
        auto strong = get_strong();
        Report(L"ENV", L"INFO", L"InkLab (C++) " + ExeDir() + ExeName() + L".exe; compositor " + g_compositorStatus + L", in use " + g_engineInUse +
            Fmt(L"; INK_CONTAINER_PARITY=%s, INK_STENCIL_PARITY=%s", B(ContainerParity), B(StencilParity)));
        Report(L"ENV", L"INFO", ModuleInfo(L"Microsoft.UI.Xaml.dll"));
        Report(L"ENV", L"INFO", ModuleInfo(L"Microsoft.UI.Xaml.Controls.dll"));

        auto a = NewCanvas();
        auto b = NewCanvas();
        SelfTestHostA().Child(a);
        SelfTestHostB().Child(b);
        co_await WaitLoaded(a);
        co_await WaitLoaded(b);
        auto pa = a.InkPresenter();
        auto container = pa.StrokeContainer();

        try // S01
        {
            if (!g_systemRequested) { Verdict(L"S01", g_engineInUse == L"lifted", L"lifted requested, in use " + g_engineInUse); }
            else if (g_engineInUse == L"system") { Verdict(L"S01", true, L"system requested and in use"); }
            else if (g_compositorStatus.find(L"=> True") != std::wstring::npos) { Verdict(L"S01", false, L"system engaged (" + g_compositorStatus + L") but the root visual is on the lifted compositor"); }
            else { Report(L"S01", L"SKIP", L"system compositor refused (" + g_compositorStatus + L"); it needs the LAF token or the RenderingEngine\\Switcher registry override"); }
        }
        catch (...) { Threw(L"S01", L"compositor"); }

        try // S02
        {
            pa.InputDeviceTypes(CoreInputDeviceTypes::Pen);
            auto pen = pa.InputDeviceTypes();
            pa.InputDeviceTypes(AllDevices);
            Verdict(L"S02", pen == CoreInputDeviceTypes::Pen && pa.InputDeviceTypes() == AllDevices, L"Pen => " + DevicesName(pen) + L"; all => " + DevicesName(pa.InputDeviceTypes()));
        }
        catch (...) { Threw(L"S02", L"InputDeviceTypes"); }

        try // S03
        {
            pa.IsInputEnabled(false);
            bool off = pa.IsInputEnabled();
            pa.IsInputEnabled(true);
            Verdict(L"S03", !off && pa.IsInputEnabled(), Fmt(L"false => %s; true => %s", B(off), B(pa.IsInputEnabled())));
        }
        catch (...) { Threw(L"S03", L"IsInputEnabled"); }

        try // S04
        {
            auto config = pa.InputProcessingConfiguration();
            std::wstring seen;
            bool ok = true;
            for (auto mode : { InkInputProcessingMode::None, InkInputProcessingMode::Erasing, InkInputProcessingMode::Inking })
            {
                config.Mode(mode);
                ok &= config.Mode() == mode;
                seen += std::wstring(seen.empty() ? L"" : L", ") + ModeName(mode) + L"=>" + ModeName(config.Mode());
            }
            config.RightDragAction(InkInputRightDragAction::AllowProcessing);
            auto allow = config.RightDragAction();
            config.RightDragAction(InkInputRightDragAction::LeaveUnprocessed);
            ok &= allow == InkInputRightDragAction::AllowProcessing && config.RightDragAction() == InkInputRightDragAction::LeaveUnprocessed;
            Verdict(L"S04", ok, L"Mode " + seen + L"; RightDragAction AllowProcessing=>" + RightDragName(allow) + L", LeaveUnprocessed=>" + RightDragName(config.RightDragAction()));
        }
        catch (...) { Threw(L"S04", L"InputProcessingConfiguration"); }

        try // S05
        {
            auto config = pa.InputConfiguration();
            bool barrel = config.IsPrimaryBarrelButtonInputEnabled();
            bool eraser = config.IsEraserInputEnabled();
            config.IsPrimaryBarrelButtonInputEnabled(!barrel);
            config.IsEraserInputEnabled(!eraser);
            bool ok = config.IsPrimaryBarrelButtonInputEnabled() == !barrel && config.IsEraserInputEnabled() == !eraser;
            config.IsPrimaryBarrelButtonInputEnabled(barrel);
            config.IsEraserInputEnabled(eraser);
            Verdict(L"S05", ok, Fmt(L"defaults barrel=%s eraser=%s; both toggled and restored", B(barrel), B(eraser)));
        }
        catch (...) { Threw(L"S05", L"InputConfiguration"); }

        try // S06
        {
            std::wstring seen;
            bool ok = true;
            for (auto value : { InkHighContrastAdjustment::UseSystemColorsWhenNecessary, InkHighContrastAdjustment::UseSystemColors, InkHighContrastAdjustment::UseOriginalColors })
            {
                pa.HighContrastAdjustment(value);
                ok &= pa.HighContrastAdjustment() == value;
                seen += std::wstring(seen.empty() ? L"" : L", ") + HighContrastName(value) + L"=>" + HighContrastName(pa.HighContrastAdjustment());
            }
            pa.HighContrastAdjustment(InkHighContrastAdjustment::UseSystemColorsWhenNecessary);
            Verdict(L"S06", ok, seen);
        }
        catch (...) { Threw(L"S06", L"HighContrastAdjustment"); }

        try // S07
        {
            auto const red = Microsoft::UI::Colors::Red();
            auto const yellow = Microsoft::UI::Colors::Yellow();
            Inking::InkDrawingAttributes pen;
            pen.Color(red);
            pen.Size({ 7, 7 });
            pen.FitToCurve(false);
            pen.IgnorePressure(true);
            pen.IgnoreTilt(true);
            pen.PenTip(Inking::PenTipShape::Rectangle);
            pa.UpdateDefaultDrawingAttributes(pen);
            auto p = pa.CopyDefaultDrawingAttributes();
            bool penOk = p.Color() == red && std::abs(p.Size().Width - 7) < 0.01 && !p.FitToCurve() && p.IgnorePressure() && p.IgnoreTilt() && p.PenTip() == Inking::PenTipShape::Rectangle;

            auto pencil = Inking::InkDrawingAttributes::CreateForPencil();
            pencil.PencilProperties().Opacity(0.5);
            pa.UpdateDefaultDrawingAttributes(pencil);
            auto c = pa.CopyDefaultDrawingAttributes();
            bool pencilOk = c.Kind() == Inking::InkDrawingAttributesKind::Pencil && std::abs(c.PencilProperties().Opacity() - 0.5) < 0.01;

            Inking::InkDrawingAttributes highlighter;
            highlighter.DrawAsHighlighter(true);
            highlighter.Color(yellow);
            highlighter.Size({ 10, 10 });
            pa.UpdateDefaultDrawingAttributes(highlighter);
            auto h = pa.CopyDefaultDrawingAttributes();
            bool highlighterOk = h.DrawAsHighlighter() && h.Color() == yellow;

            auto copy = pa.CopyDefaultDrawingAttributes();
            copy.Color(Microsoft::UI::Colors::Blue());
            bool isCopy = pa.CopyDefaultDrawingAttributes().Color() == yellow;
            pa.UpdateDefaultDrawingAttributes(Inking::InkDrawingAttributes());
            Verdict(L"S07", penOk && pencilOk && highlighterOk && isCopy, Fmt(L"pen=%s, pencil=%s, highlighter=%s, CopyDefaultDrawingAttributes returns a copy=%s",
                B(penOk), B(pencilOk), B(highlighterOk), B(isCopy)));
        }
        catch (...) { Threw(L"S07", L"drawing attributes"); }

        try // S08
        {
            pa.SetPredefinedConfiguration(Inking::InkPresenterPredefinedConfiguration::SimpleMultiplePointer);
            pa.SetPredefinedConfiguration(Inking::InkPresenterPredefinedConfiguration::SimpleSinglePointer);
            Verdict(L"S08", true, L"SimpleMultiplePointer and SimpleSinglePointer accepted");
        }
        catch (...) { Threw(L"S08", L"SetPredefinedConfiguration"); }

        try // S09
        {
            container.Clear();
            container.AddStroke(MakeLine(pa, 20, 20, 200, 20));
            std::vector<Inking::InkStroke> more{ MakeLine(pa, 20, 60, 200, 60), MakeLine(pa, 20, 100, 200, 100), MakeLine(pa, 20, 140, 200, 140) };
            container.AddStrokes(more);
            auto strokes = container.GetStrokes();
            auto byId = container.GetStrokeById(strokes.GetAt(2).Id());
            auto bounds = container.BoundingRect();
            Verdict(L"S09", strokes.Size() == 4 && byId && byId.Id() == strokes.GetAt(2).Id() && bounds.Width > 150 && bounds.Height > 100,
                Fmt(L"AddStroke+AddStrokes => %u (expected 4), GetStrokeById found=%s, BoundingRect %.0fx%.0f", strokes.Size(), B(byId != nullptr), bounds.Width, bounds.Height));
        }
        catch (...) { Threw(L"S09", L"stroke container"); }

        try // S10
        {
            auto b0 = container.BoundingRect();
            auto all = container.SelectWithPolyLine(RectLoop(b0, 10));
            uint32_t selected = CountSelected(container);
            auto moved = container.MoveSelected({ 10, 10 });
            for (auto const& s : container.GetStrokes())
            {
                s.Selected(false);
            }
            container.SelectWithLine({ 0, 70 }, { 400, 70 });
            uint32_t lineSelected = CountSelected(container);
            container.DeleteSelected();
            uint32_t left = container.GetStrokes().Size();
            Verdict(L"S10", selected == 4 && std::abs(moved.X - all.X - 10) < 1 && lineSelected == 1 && left == 3,
                Fmt(L"SelectWithPolyLine selected %u/4, MoveSelected x %.0f->%.0f, SelectWithLine selected %u (expected 1), DeleteSelected left %u (expected 3)",
                    selected, all.X, moved.X, lineSelected, left));
        }
        catch (...) { Threw(L"S10", L"selection"); }

        try // S11
        {
            container.GetStrokes().GetAt(0).Selected(true);
            container.CopySelectedToClipboard();
            co_await Wait(100);
            bool can = container.CanPasteFromClipboard();
            uint32_t before = container.GetStrokes().Size();
            Rect rect{};
            if (can)
            {
                rect = container.PasteFromClipboard({ 250, 250 });
            }
            uint32_t after = container.GetStrokes().Size();
            Verdict(L"S11", can && after == before + 1 && rect.Width > 0, Fmt(L"CanPasteFromClipboard=%s, paste %u->%u, rect %.0fx%.0f", B(can), before, after, rect.Width, rect.Height));
        }
        catch (...) { Threw(L"S11", L"clipboard"); }

        try // S12
        {
            uint32_t saved = container.GetStrokes().Size();
            InMemoryRandomAccessStream isf;
            co_await container.SaveAsync(isf);
            InMemoryRandomAccessStream gif;
            co_await container.SaveAsync(gif, Inking::InkPersistenceFormat::GifWithEmbeddedIsf);
            DataReader reader(gif.GetInputStreamAt(0));
            co_await reader.LoadAsync(3);
            uint8_t g = reader.ReadByte(), i = reader.ReadByte(), f = reader.ReadByte();
            reader.DetachStream();
            bool isGif = g == 'G' && i == 'I' && f == 'F';
            container.AddStroke(MakeLine(pa, 20, 300, 200, 300));
            co_await container.LoadAsync(isf.GetInputStreamAt(0));
            uint32_t afterIsf = container.GetStrokes().Size();
            container.Clear();
            co_await container.LoadAsync(gif.GetInputStreamAt(0));
            uint32_t afterGif = container.GetStrokes().Size();
            Verdict(L"S12", isf.Size() > 0 && isGif && afterIsf == saved && afterGif == saved,
                Fmt(L"ISF %llu bytes, GIF %llu bytes (GIF header=%s); LoadAsync(ISF) => %u, LoadAsync(GIF) => %u (expected %u, replace not append)",
                    isf.Size(), gif.Size(), B(isGif), afterIsf, afterGif, saved));
        }
        catch (...) { Threw(L"S12", L"save/load"); }

        try // S13
        {
            auto collected = pa.StrokesCollected(auto_revoke, [](auto&&, auto&&) {});
            auto erased = pa.StrokesErased(auto_revoke, [](auto&&, auto&&) {});
            auto input = pa.StrokeInput();
            auto noop = [](auto&&, auto&&) {};
            auto e1 = input.StrokeStarted(auto_revoke, noop);
            auto e2 = input.StrokeContinued(auto_revoke, noop);
            auto e3 = input.StrokeEnded(auto_revoke, noop);
            auto e4 = input.StrokeCanceled(auto_revoke, noop);
            auto u = pa.UnprocessedInput();
            auto u1 = u.PointerEntered(auto_revoke, noop);
            auto u2 = u.PointerHovered(auto_revoke, noop);
            auto u3 = u.PointerExited(auto_revoke, noop);
            auto u4 = u.PointerPressed(auto_revoke, noop);
            auto u5 = u.PointerMoved(auto_revoke, noop);
            auto u6 = u.PointerReleased(auto_revoke, noop);
            auto u7 = u.PointerLost(auto_revoke, noop);
            bool ok = Same(input.InkPresenter(), pa) && Same(u.InkPresenter(), pa) && Same(pa.StrokeInput(), input);
            Verdict(L"S13", ok, L"StrokesCollected/Erased, StrokeInput (4) and UnprocessedInput (7) events add/remove; StrokeInput.InkPresenter and UnprocessedInput.InkPresenter return the presenter");
        }
        catch (...) { Threw(L"S13", L"events and back-pointers"); }

        try // S14
        {
            auto source = CoreWetStrokeUpdateSource::Create(pa);
            auto again = CoreWetStrokeUpdateSource::Create(pa);
            auto noop = [](auto&&, auto&&) {};
            {
                auto w1 = source.WetStrokeStarting(auto_revoke, noop);
                auto w2 = source.WetStrokeContinuing(auto_revoke, noop);
                auto w3 = source.WetStrokeStopping(auto_revoke, noop);
                auto w4 = source.WetStrokeCompleted(auto_revoke, noop);
                auto w5 = source.WetStrokeCanceled(auto_revoke, noop);
            }
            bool same = Same(source, again);
            bool back = Same(source.InkPresenter(), pa);
            Verdict(L"S14", same && back, Fmt(L"Create returns the same instance=%s, InkPresenter back-pointer=%s; 5 events add/remove", B(same), B(back)));
        }
        catch (...) { Threw(L"S14", L"CoreWetStrokeUpdateSource"); }

        try // S15
        {
            auto dry = NewCanvas();
            auto sync = dry.InkPresenter().ActivateCustomDrying();
            SelfTestHostB().Child(dry);
            co_await WaitLoaded(dry);
            auto strokes = sync.BeginDry();
            sync.EndDry();
            SelfTestHostB().Child(b);
            co_await WaitLoaded(b);
            Verdict(L"S15", sync && strokes, Fmt(L"ActivateCustomDrying before load returned a synchronizer; BeginDry with nothing collected => %u stroke(s); EndDry ok", strokes ? strokes.Size() : 0u));
        }
        catch (...) { Threw(L"S15", L"ActivateCustomDrying"); }

        co_await RunToolbarSelfTestsAsync(a, b);
        co_await RunLifetimeSelfTestsAsync();
        SelfTestHostA().Child(a);
        SelfTestHostB().Child(b);
        co_await WaitLoaded(a);
        co_await WaitLoaded(b);

        try // S30
        {
            auto start = std::chrono::steady_clock::now();
            container.Clear();
            std::vector<Inking::InkStroke> strokes;
            for (int i = 0; i < 500; i++)
            {
                strokes.push_back(MakeLine(pa, 10 + i % 50 * 6, 10 + i / 50 * 20, 40 + i % 50 * 6, 20 + i / 50 * 20));
            }
            container.AddStrokes(strokes);
            uint32_t count = container.GetStrokes().Size();
            container.Clear();
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            Verdict(L"S30", count == 500, Fmt(L"AddStrokes(500) => %u, %lld ms including Clear", count, static_cast<long long>(ms)));
        }
        catch (...) { Threw(L"S30", L"500-stroke stress"); }

        try // S31
        {
            auto canvasPeer = FrameworkElementAutomationPeer::CreatePeerForElement(a);
            auto toolbar = SelfTestToolbarHost().Children().GetAt(0).as<InkToolbar>();
            std::wstring unnamedTypes;
            int unnamed = 0;
            // Only buttons the toolbar actually hosts: like UWP (RS2+), it does not show an InkToolbarRulerButton.
            for (auto const& child : toolbar.Children())
            {
                if (auto fe = child.try_as<FrameworkElement>(); fe && fe.IsLoaded())
                {
                    auto peer = FrameworkElementAutomationPeer::CreatePeerForElement(fe);
                    if (!peer || peer.GetName().empty())
                    {
                        unnamed++;
                        unnamedTypes += (unnamedTypes.empty() ? L"" : L",") + ShortClassName(fe);
                    }
                }
            }
            auto toolbarPeer = FrameworkElementAutomationPeer::CreatePeerForElement(toolbar);
            auto report = BuildA11yReport();
            Verdict(L"S31", canvasPeer && toolbarPeer && unnamed == 0,
                L"InkCanvas peer=" + PeerType(canvasPeer) + L", InkToolbar peer=" + PeerType(toolbarPeer) +
                Fmt(L", toolbar children without a name=%d [", unnamed) + unnamedTypes + Fmt(L"]; main-window report: %d loaded peers, %d problem(s)", report.Peers, report.Problems));
        }
        catch (...) { Threw(L"S31", L"accessibility peers"); }

        try // S32
        {
            double scale = a.XamlRoot().RasterizationScale();
            container.Clear();
            container.AddStroke(MakeLine(pa, 4, 4, a.ActualWidth() - 4, a.ActualHeight() - 4));
            auto r = container.BoundingRect();
            container.Clear();
            bool inside = r.X + r.Width <= a.ActualWidth() + 4 && r.Y + r.Height <= a.ActualHeight() + 4;
            Verdict(L"S32", scale > 0 && inside, Fmt(L"RasterizationScale=%.2f; DIP diagonal bounds right/bottom %.0f/%.0f within canvas %.0fx%.0f",
                scale, r.X + r.Width, r.Y + r.Height, a.ActualWidth(), a.ActualHeight()));
        }
        catch (...) { Threw(L"S32", L"DPI"); }

        // P1-P14 on the self-test canvases and a fresh toolbar with a ruler button.
        SelfTestToolbarHost().Children().Clear();
        auto parityToolbar = NewSelfTestToolbar();
        InkToolbarRulerButton rulerButton;
        parityToolbar.Children().Append(rulerButton);
        parityToolbar.TargetInkCanvas(a);
        m_pA = a;
        m_pB = b;
        m_pToolbar = parityToolbar;
        m_pRulerButton = rulerButton;
        HookParityToolbar(parityToolbar);
        co_await WaitLoaded(parityToolbar, 300);
        a.InkPresenter().StrokeContainer().Clear();
        co_await RunAllParity();
    }

    IAsyncAction MainWindow::RunToolbarSelfTestsAsync(InkCanvas a, InkCanvas b)
    {
        auto strong = get_strong();
        try // S16
        {
            struct Case { InkToolbarInitialControls Controls; bool Pens; bool Eraser; };
            std::wstring results;
            bool ok = true;
            for (auto const& c : { Case{ InkToolbarInitialControls::All, true, true }, Case{ InkToolbarInitialControls::None, false, false },
                                   Case{ InkToolbarInitialControls::PensOnly, true, false }, Case{ InkToolbarInitialControls::AllExceptPens, false, true } })
            {
                SelfTestToolbarHost().Children().Clear();
                auto toolbar = NewSelfTestToolbar(c.Controls);
                toolbar.TargetInkCanvas(a);
                co_await WaitLoaded(toolbar);
                bool hasPen = toolbar.GetToolButton(InkToolbarTool::BallpointPen) != nullptr;
                bool hasEraser = toolbar.GetToolButton(InkToolbarTool::Eraser) != nullptr;
                ok &= hasPen == c.Pens && hasEraser == c.Eraser;
                results += (results.empty() ? L"" : L"; ") + std::wstring(InitialControlsName(c.Controls)) + Fmt(L": pen=%s eraser=%s", B(hasPen), B(hasEraser));
            }
            Verdict(L"S16", ok, results);
        }
        catch (...) { Threw(L"S16", L"InitialControls"); }

        SelfTestToolbarHost().Children().Clear();
        auto tb = NewSelfTestToolbar();
        tb.TargetInkCanvas(a);
        co_await WaitLoaded(tb, 300);
        auto toolChanged = std::make_shared<int>(0);
        auto attrsChanged = std::make_shared<int>(0);
        auto stencilChanged = std::make_shared<int>(0);
        tb.ActiveToolChanged([toolChanged](auto&&, auto&&) { (*toolChanged)++; });
        tb.InkDrawingAttributesChanged([attrsChanged](auto&&, auto&&) { (*attrsChanged)++; });
        tb.IsStencilButtonCheckedChanged([stencilChanged](auto&&, auto&&) { (*stencilChanged)++; });
        tb.EraseAllClicked([](auto&&, auto&&) {});

        try // S17
        {
            bool ok = true;
            for (auto p : { InkToolbarButtonFlyoutPlacement::Auto, InkToolbarButtonFlyoutPlacement::Top, InkToolbarButtonFlyoutPlacement::Bottom,
                            InkToolbarButtonFlyoutPlacement::Left, InkToolbarButtonFlyoutPlacement::Right })
            {
                tb.ButtonFlyoutPlacement(p);
                ok &= tb.ButtonFlyoutPlacement() == p;
            }
            tb.Orientation(Orientation::Vertical);
            auto vertical = tb.Orientation();
            tb.Orientation(Orientation::Horizontal);
            tb.ButtonFlyoutPlacement(InkToolbarButtonFlyoutPlacement::Auto);
            Verdict(L"S17", ok && vertical == Orientation::Vertical, Fmt(L"all 5 ButtonFlyoutPlacement values round-trip=%s; Orientation Vertical=>%s",
                B(ok), vertical == Orientation::Vertical ? L"Vertical" : L"Horizontal"));
        }
        catch (...) { Threw(L"S17", L"placement and orientation"); }

        try // S18
        {
            int before = *toolChanged;
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::Pencil));
            co_await Wait(100);
            bool pencil = a.InkPresenter().CopyDefaultDrawingAttributes().Kind() == Inking::InkDrawingAttributesKind::Pencil;
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::Highlighter));
            co_await Wait(100);
            bool highlighter = a.InkPresenter().CopyDefaultDrawingAttributes().DrawAsHighlighter();
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::Eraser));
            co_await Wait(100);
            bool erasing = a.InkPresenter().InputProcessingConfiguration().Mode() == InkInputProcessingMode::Erasing;
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::BallpointPen));
            co_await Wait(100);
            bool inking = a.InkPresenter().InputProcessingConfiguration().Mode() == InkInputProcessingMode::Inking;
            int events = *toolChanged - before;
            Verdict(L"S18", pencil && highlighter && erasing && inking && events >= 4,
                Fmt(L"pencil kind=%s, highlighter=%s, eraser => Erasing=%s, ballpoint => Inking=%s, ActiveToolChanged x%d", B(pencil), B(highlighter), B(erasing), B(inking), events));
        }
        catch (...) { Threw(L"S18", L"ActiveTool"); }

        try // S19
        {
            auto pen = tb.GetToolButton(InkToolbarTool::BallpointPen).as<InkToolbarPenButton>();
            int before = *attrsChanged;
            uint32_t paletteCount = pen.Palette().Size();
            pen.SelectedBrushIndex(paletteCount > 3 ? 3 : 1);
            pen.SelectedStrokeWidth(12);
            co_await Wait(150);
            auto attrs = a.InkPresenter().CopyDefaultDrawingAttributes();
            auto brush = pen.SelectedBrush().try_as<SolidColorBrush>();
            bool colorOk = brush && attrs.Color() == brush.Color();
            bool ok = colorOk && std::abs(attrs.Size().Width - 12) < 0.5 && *attrsChanged > before;
            Verdict(L"S19", ok, Fmt(L"palette %u brushes, width %.0f-%.0f; after index %d + width 12: target color ", paletteCount, pen.MinStrokeWidth(), pen.MaxStrokeWidth(), pen.SelectedBrushIndex()) +
                ColorText(attrs.Color()) + L" (brush " + (brush ? ColorText(brush.Color()) : std::wstring(L"null")) +
                Fmt(L"), size %.1f, InkDrawingAttributesChanged x%d", attrs.Size().Width, *attrsChanged - before));
        }
        catch (...) { Threw(L"S19", L"pen button"); }

        try // S20
        {
            auto eraser = tb.GetToolButton(InkToolbarTool::Eraser).as<InkToolbarEraserButton>();
            bool initial = eraser.IsClearAllVisible();
            eraser.IsClearAllVisible(false);
            bool off = eraser.IsClearAllVisible();
            eraser.IsClearAllVisible(true);
            Verdict(L"S20", initial && !off && eraser.IsClearAllVisible(), Fmt(L"IsClearAllVisible default=%s, false=>%s; EraseAllClicked subscribed (clicking it is manual)", B(initial), B(off)));
        }
        catch (...) { Threw(L"S20", L"eraser clear-all"); }

        try // S21
        {
            winrt::InkLabCpp::CalligraphyPen calligraphy;
            InkToolbarCustomPenButton penButton;
            penButton.CustomPen(calligraphy);
            penButton.Palette(single_threaded_vector<Brush>({ SolidColorBrush(Microsoft::UI::Colors::DarkRed()) }));
            penButton.ConfigurationContent(InkToolbarPenConfigurationControl());
            InkToolbarCustomToolButton toolButton;
            TextBlock toolContent;
            toolContent.Text(L"tool");
            toolButton.ConfigurationContent(toolContent);
            InkToolbarCustomToggleButton toggle;
            AutomationProperties::SetName(penButton, L"Calligraphy pen");
            AutomationProperties::SetName(toolButton, L"Custom tool");
            AutomationProperties::SetName(toggle, L"Custom toggle");
            tb.Children().Append(penButton);
            tb.Children().Append(toolButton);
            tb.Children().Append(toggle);
            co_await Wait(200);
            tb.ActiveTool(penButton);
            co_await Wait(150);
            auto attrs = a.InkPresenter().CopyDefaultDrawingAttributes();
            bool customPenOk = calligraphy.CreateCount() > 0 && attrs.PenTip() == Inking::PenTipShape::Rectangle && attrs.IgnorePressure();
            tb.ActiveTool(toolButton);
            co_await Wait(150);
            auto mode = a.InkPresenter().InputProcessingConfiguration().Mode();
            auto foundToggle = tb.GetToggleButton(InkToolbarToggle::Custom);
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::BallpointPen));
            co_await Wait(100);
            Verdict(L"S21", customPenOk && mode == InkInputProcessingMode::None,
                Fmt(L"CustomPen override CreateInkDrawingAttributesCore called x%d (expected >0), tip %s (expected Rectangle), IgnorePressure=%s; custom tool => Mode %s (expected None); GetToggleButton(Custom)=%s (UWP returns null for Custom)",
                    calligraphy.CreateCount(), PenTipName(attrs.PenTip()), B(attrs.IgnorePressure()), ModeName(mode), foundToggle ? L"found" : L"null"));
        }
        catch (...) { Threw(L"S21", L"custom buttons"); }

        try // S22
        {
            tb.TargetInkCanvas(a);
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::Pencil));
            co_await Wait(100);
            tb.TargetInkCanvas(b);
            co_await Wait(100);
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::Highlighter));
            co_await Wait(100);
            auto aKind = a.InkPresenter().CopyDefaultDrawingAttributes().Kind();
            bool bHighlighter = b.InkPresenter().CopyDefaultDrawingAttributes().DrawAsHighlighter();
            tb.TargetInkCanvas(nullptr);
            tb.TargetInkPresenter(a.InkPresenter());
            co_await Wait(100);
            bool presenterTarget = Same(tb.TargetInkPresenter(), a.InkPresenter());
            tb.ActiveTool(tb.GetToolButton(InkToolbarTool::BallpointPen));
            co_await Wait(100);
            auto aBack = a.InkPresenter().CopyDefaultDrawingAttributes().Kind();
            tb.TargetInkPresenter(nullptr);
            tb.TargetInkCanvas(a);
            Verdict(L"S22", aKind == Inking::InkDrawingAttributesKind::Pencil && bHighlighter && presenterTarget && aBack == Inking::InkDrawingAttributesKind::Default,
                Fmt(L"A kept pencil after retarget=%s, B highlighter=%s, TargetInkPresenter round-trip=%s, ballpoint via TargetInkPresenter => A %s",
                    AttributesKindName(aKind), B(bHighlighter), B(presenterTarget), AttributesKindName(aBack)));
        }
        catch (...) { Threw(L"S22", L"target switching"); }

        try // S23
        {
            auto stencil = tb.GetMenuButton(InkToolbarMenuKind::Stencil).as<InkToolbarStencilButton>();
            int before = *stencilChanged;
            stencil.SelectedStencil(InkToolbarStencilKind::Ruler);
            tb.IsStencilButtonChecked(true);
            co_await Wait(200);
            bool ruler = IsShown(stencil.Ruler());
            // As in UWP, changing SelectedStencil hides the old stencil and unchecks the button.
            stencil.SelectedStencil(InkToolbarStencilKind::Protractor);
            co_await Wait(100);
            bool rulerHiddenBySwitch = !IsShown(stencil.Ruler());
            // UWP unchecks only the toggle, so IsStencilButtonChecked is still true; reset it so true is a change.
            tb.IsStencilButtonChecked(false);
            tb.IsStencilButtonChecked(true);
            co_await Wait(200);
            bool protractor = IsShown(stencil.Protractor());
            tb.IsStencilButtonChecked(false);
            co_await Wait(200);
            bool hidden = !IsShown(stencil.Ruler()) && !IsShown(stencil.Protractor());
            // Main has no MUX protractor type, so StencilButton.Protractor stays null there.
            bool protractorOk = protractor || (!StencilParity && !stencil.Protractor());
            int events = *stencilChanged - before;
            Verdict(L"S23", ruler && rulerHiddenBySwitch && protractorOk && hidden && events > 0,
                Fmt(L"ruler shown=%s, ruler hidden by switching SelectedStencil=%s, protractor shown=%s (Protractor %s), both hidden after uncheck=%s, IsStencilButtonCheckedChanged x%d; IsRulerItemVisible=%s, IsProtractorItemVisible=%s",
                    B(ruler), B(rulerHiddenBySwitch), B(protractor), stencil.Protractor() ? L"exists" : L"null", B(hidden), events, B(stencil.IsRulerItemVisible()), B(stencil.IsProtractorItemVisible())));
        }
        catch (...) { Threw(L"S23", L"stencil button"); }

        try // S24
        {
            InkToolbarRulerButton rulerButton;
            tb.Children().Append(rulerButton);
            co_await Wait(200);
            auto stencil = tb.GetMenuButton(InkToolbarMenuKind::Stencil).as<InkToolbarStencilButton>();
            tb.IsRulerButtonChecked(true);
            co_await Wait(150);
            auto found = tb.GetToggleButton(InkToolbarToggle::Ruler);
            bool shown = IsShown(stencil.Ruler());
            bool buttonChecked = found && found.IsChecked() && found.IsChecked().Value();
            tb.IsRulerButtonChecked(false);
            co_await Wait(150);
            bool hidden = !IsShown(stencil.Ruler());
            Verdict(L"S24", found && shown && hidden, Fmt(L"GetToggleButton(Ruler)=%s, IsRulerButtonChecked=true shows the ruler=%s (toggle IsChecked=%s), false hides it=%s",
                found ? L"found" : L"null", B(shown), B(buttonChecked), B(hidden)));
        }
        catch (...) { Threw(L"S24", L"ruler toggle"); }

        try // S25
        {
            auto orphan = NewSelfTestToolbar();
            co_await WaitLoaded(orphan);
            orphan.ActiveTool(orphan.GetToolButton(InkToolbarTool::Pencil));
            orphan.IsStencilButtonChecked(true);
            orphan.IsStencilButtonChecked(false);
            uint32_t index = 0;
            if (SelfTestToolbarHost().Children().IndexOf(orphan, index))
            {
                SelfTestToolbarHost().Children().RemoveAt(index);
            }
            Verdict(L"S25", true, L"a toolbar without TargetInkCanvas/TargetInkPresenter accepts tool and stencil changes");
        }
        catch (...) { Threw(L"S25", L"no target"); }
    }

    IAsyncAction MainWindow::RunLifetimeSelfTestsAsync()
    {
        auto strong = get_strong();
        try // S26
        {
            auto canvas = NewCanvas();
            auto loaded = std::make_shared<int>(0);
            auto unloaded = std::make_shared<int>(0);
            auto r1 = canvas.Loaded(auto_revoke, [loaded](auto&&, auto&&) { (*loaded)++; });
            auto r2 = canvas.Unloaded(auto_revoke, [unloaded](auto&&, auto&&) { (*unloaded)++; });
            auto host = SelfTestHostB();
            auto previous = host.Child();
            host.Child(canvas);
            co_await WaitLoaded(canvas);
            canvas.InkPresenter().StrokeContainer().AddStroke(MakeLine(canvas.InkPresenter(), 10, 10, 100, 100));
            host.Child(nullptr);
            co_await Wait(150);
            SelfTestHostA().Child(nullptr);
            SelfTestHostA().Child(canvas);
            co_await WaitLoaded(canvas);
            uint32_t count = canvas.InkPresenter().StrokeContainer().GetStrokes().Size();
            canvas.InkPresenter().StrokeContainer().AddStroke(MakeLine(canvas.InkPresenter(), 10, 50, 100, 150));
            uint32_t after = canvas.InkPresenter().StrokeContainer().GetStrokes().Size();
            canvas.Visibility(Visibility::Collapsed);
            co_await Wait(50);
            canvas.Visibility(Visibility::Visible);
            SelfTestHostA().Child(nullptr);
            host.Child(previous);
            Verdict(L"S26", count == 1 && after == 2 && *loaded >= 2 && *unloaded >= 1,
                Fmt(L"Loaded x%d, Unloaded x%d; strokes kept across remove/re-add into another parent=%u (expected 1), still editable=%u", *loaded, *unloaded, count, after));
        }
        catch (...) { Threw(L"S26", L"unload/reload"); }

        try // S27
        {
            for (int i = 0; i < 30; i++)
            {
                auto canvas = NewCanvas();
                SelfTestHostA().Child(canvas);
                co_await Wait(i % 5 == 0 ? 40 : 10);
                canvas.InkPresenter().StrokeContainer().AddStroke(MakeLine(canvas.InkPresenter(), 0, 0, 50, 50));
                SelfTestHostA().Child(nullptr);
                if (i % 3 == 0)
                {
                    SelfTestHostA().Child(canvas);
                    co_await Wait(10);
                    SelfTestHostA().Child(nullptr);
                }
            }
            Verdict(L"S27", true, L"30 create/add-stroke/remove/re-add cycles without an exception");
        }
        catch (...) { Threw(L"S27", L"add/remove stress"); }

        try // S28
        {
            InkPresenter presenter{ nullptr };
            {
                auto canvas = NewCanvas();
                SelfTestHostA().Child(canvas);
                co_await WaitLoaded(canvas);
                presenter = canvas.InkPresenter();
                SelfTestHostA().Child(nullptr);
            }
            co_await Wait(150);
            try
            {
                uint32_t n = presenter.StrokeContainer().GetStrokes().Size();
                Report(L"S28", L"PASS", Fmt(L"presenter still answers after its canvas was released (%u strokes; the canvas may still be alive)", n));
            }
            catch (hresult_error const& ex)
            {
                if (ex.code() != RO_E_CLOSED_HR)
                {
                    throw;
                }
                Report(L"S28", L"PASS", L"presenter throws RO_E_CLOSED after its canvas shut down");
            }
        }
        catch (...) { Threw(L"S28", L"orphan presenter"); }

        try // S29
        {
            auto w1 = OpenInkWindow();
            auto w2 = OpenInkWindow();
            co_await Wait(400);
            bool ok = true;
            for (auto const& w : { w1, w2 })
            {
                InkCanvas canvas{ nullptr };
                for (auto const& child : w.Content().as<Grid>().Children())
                {
                    if (auto c = child.try_as<InkCanvas>()) { canvas = c; break; }
                }
                canvas.InkPresenter().StrokeContainer().AddStroke(MakeLine(canvas.InkPresenter(), 10, 10, 200, 200));
                ok &= canvas.InkPresenter().StrokeContainer().GetStrokes().Size() == 1 && !Same(canvas.XamlRoot(), RootGrid().XamlRoot());
            }
            // Move one canvas between XamlRoots and back.
            auto moving = NewCanvas();
            SelfTestHostA().Child(moving);
            co_await WaitLoaded(moving);
            moving.InkPresenter().StrokeContainer().AddStroke(MakeLine(moving.InkPresenter(), 10, 10, 60, 60));
            SelfTestHostA().Child(nullptr);
            auto other = w1.Content().as<Grid>();
            Grid::SetRow(moving, 1);
            other.Children().Append(moving);
            co_await WaitLoaded(moving);
            bool inOther = Same(moving.XamlRoot(), other.XamlRoot());
            uint32_t index = 0;
            if (other.Children().IndexOf(moving, index))
            {
                other.Children().RemoveAt(index);
            }
            SelfTestHostA().Child(moving);
            co_await WaitLoaded(moving);
            uint32_t kept = moving.InkPresenter().StrokeContainer().GetStrokes().Size();
            SelfTestHostA().Child(nullptr);
            w1.Close();
            w2.Close();
            co_await Wait(200);
            Verdict(L"S29", ok && inOther && kept == 1, Fmt(L"two extra windows ink independently=%s; canvas moved to another window's XamlRoot=%s and back with strokes=%u", B(ok), B(inOther), kept));
        }
        catch (...) { Threw(L"S29", L"multiple windows"); }
    }
}
