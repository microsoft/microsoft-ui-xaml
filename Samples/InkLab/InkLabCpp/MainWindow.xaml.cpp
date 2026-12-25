// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

// Core (header, relaunch, logging) and scenarios 1-4: DPI, custom drying, save/load, lifetime.

#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif
#include "Helpers.h"

using namespace winrt;
using namespace std::chrono_literals;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Windows::Foundation;
using namespace Windows::Storage;
using namespace Windows::Storage::Streams;
using namespace InkLabHelpers;
namespace Inking = Windows::UI::Input::Inking;
using XamlWindow = Microsoft::UI::Xaml::Window;
using XamlPolyline = Microsoft::UI::Xaml::Shapes::Polyline;

namespace winrt::InkLabCpp::implementation
{
    MainWindow::MainWindow()
    {
        InitializeComponent();
        Title(g_systemRequested ? L"InkLab (C++) [system?]" : L"InkLab (C++) [lifted]");
    }

    void MainWindow::OnRootLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        m_dispatcher = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();

        // Report the engine actually in use, not just what was requested.
        std::wstring probe;
        try
        {
            auto compositor = Hosting::ElementCompositionPreview::GetElementVisual(RootGrid()).Compositor();
            com_ptr<::IUnknown> system;
            check_hresult(GetCompositionEngineStatics()->GetForSystemEngine(get_abi(compositor), system.put_void()));
            g_engineInUse = system ? L"system" : L"lifted";
            probe = g_engineInUse;
        }
        catch (hresult_error const& ex)
        {
            g_engineInUse = L"lifted";
            probe = Fmt(L"lifted (probe 0x%08X)", static_cast<uint32_t>(ex.code()));
        }
        Title(L"InkLab (C++) [" + g_engineInUse + L"]");
        CompositorText().Text(L"Compositor: " + g_compositorStatus + L"; in use: " + probe + L". Switch with --compositor=system|lifted or INKLAB_COMPOSITOR.");
        RelaunchButton().Content(box_value(g_engineInUse == L"system" ? L"Relaunch with Lifted" : L"Relaunch with System"));
        ApiText().Text(Fmt(L"INK_CONTAINER_PARITY=%s  INK_STENCIL_PARITY=%s", ContainerParity ? L"on" : L"off", StencilParity ? L"on" : L"off"));
        UpdateScaleText();
        RootGrid().XamlRoot().Changed([this](auto&&, auto&&) { UpdateScaleText(); });

        for (auto const& canvas : { DpiCanvas(), DryCanvas(), SaveCanvas(), ToolCanvasA(), ToolCanvasB(), InputCanvas(), AttrCanvas(),
                                    SelCanvas(), SurfaceA(), SurfaceB(), ParityCanvasA(), ParityCanvasB() })
        {
            canvas.InkPresenter().InputDeviceTypes(AllDevices);
        }
        DpiToolbar().TargetInkCanvas(DpiCanvas());
        DryToolbar().TargetInkCanvas(DryCanvas());
        SaveToolbar().TargetInkCanvas(SaveCanvas());
        InputToolbar().TargetInkCanvas(InputCanvas());
        SelToolbar().TargetInkCanvas(SelCanvas());
        SurfaceToolbarA().TargetInkCanvas(SurfaceA());
        SurfaceToolbarB().TargetInkCanvas(SurfaceB());
        DryToolbar().ActiveToolChanged({ this, &MainWindow::OnDryToolChanged });

        SetUpDpiScenario();
        SetUpCustomDryScenario();
        SetUpToolbarScenario();
        SetUpInputScenario();
        SetUpSelectionScenario();
        SetUpSurfacesScenario();
        SetUpParityScenario();
        m_ready = true;
        Log(L"Ready on the " + g_engineInUse + L" compositor. Each tab states the expected behaviour.");

        if (g_selfTestRequested)
        {
            RunSelfTestAsync(true);
        }
    }

    void MainWindow::UpdateScaleText()
    {
        double scale = RootGrid().XamlRoot() ? RootGrid().XamlRoot().RasterizationScale() : 0;
        ScaleText().Text(Fmt(L"RasterizationScale: %.2f  |  DPI canvas: %.0fx%.0f DIPs", scale, DpiCanvas().ActualWidth(), DpiCanvas().ActualHeight()));
    }

    // The engine is process-wide and fixed once a compositor exists, so switching needs a new process.
    void MainWindow::OnRelaunch(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring target = g_engineInUse == L"system" ? L"lifted" : L"system";
        wchar_t module[MAX_PATH]{};
        GetModuleFileNameW(nullptr, module, MAX_PATH);
        std::wstring commandLine = L"\"" + std::wstring(module) + L"\" --compositor=" + target;
        SetEnvironmentVariableW(L"INKLAB_COMPOSITOR", target.c_str());
        STARTUPINFOW startup{ sizeof(startup) };
        PROCESS_INFORMATION process{};
        if (CreateProcessW(module, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            Application::Current().Exit();
        }
        else
        {
            Log(Fmt(L"Relaunch FAILED, CreateProcess error %u", GetLastError()));
        }
    }

    winrt::fire_and_forget MainWindow::OnRunSelfTest(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        co_await RunSelfTestAsync(false);
    }

    // PASS / FAIL / SKIP / INFO lines; during the self-test they are also counted and written to its log.
    void MainWindow::Report(std::wstring const& id, wchar_t const* status, std::wstring const& detail)
    {
        std::wstring line = std::wstring(status) + L" " + id + L": " + detail;
        Log(line);
        SelfTestRecord(status, line);
    }

    void MainWindow::Verdict(std::wstring const& id, bool ok, std::wstring const& detail)
    {
        Report(id, ok ? L"PASS" : L"FAIL", detail);
    }

    void MainWindow::NotAvailable(std::wstring const& id, std::wstring const& detail)
    {
        Report(id, L"SKIP", L"not available in this build: " + detail);
    }

    void MainWindow::Threw(std::wstring const& id, std::wstring const& what)
    {
        hresult code = to_hresult();
        hstring message = to_message();
        Report(id, L"FAIL", (what.empty() ? L"" : what + L" ") + Fmt(L"threw 0x%08X ", static_cast<uint32_t>(code)) + std::wstring(message));
    }

    void MainWindow::Log(std::wstring const& message)
    {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        g_lastLog = message;
        auto items = LogList().Items();
        items.InsertAt(0, box_value(Fmt(L"%02u:%02u:%02u.%03u  ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds) + message));
        if (items.Size() > 300)
        {
            items.RemoveAtEnd();
        }
    }

    InkCanvas MainWindow::NewCanvas()
    {
        InkCanvas canvas;
        canvas.InkPresenter().InputDeviceTypes(AllDevices);
        return canvas;
    }

    // Callers are on the UI thread; come back to it after the delay.
    IAsyncAction MainWindow::Wait(int milliseconds)
    {
        apartment_context ui;
        co_await resume_after(std::chrono::milliseconds(milliseconds));
        co_await ui;
    }

    IAsyncAction MainWindow::WaitLoaded(FrameworkElement element, int settleMs)
    {
        for (int i = 0; i < 100 && !element.IsLoaded(); i++)
        {
            co_await Wait(20);
        }
        co_await Wait(settleMs);
    }

    Inking::InkStroke MainWindow::MakeLine(InkPresenter const& presenter, double x0, double y0, double x1, double y1)
    {
        Inking::InkStrokeBuilder builder;
        builder.SetDefaultDrawingAttributes(presenter.CopyDefaultDrawingAttributes());
        std::vector<Point> points{
            { static_cast<float>(x0), static_cast<float>(y0) },
            { static_cast<float>((x0 + x1) / 2), static_cast<float>((y0 + y1) / 2) },
            { static_cast<float>(x1), static_cast<float>(y1) } };
        return builder.CreateStroke(points);
    }

    // ---- 1. DPI and coordinates -------------------------------------------------------------

    void MainWindow::SetUpDpiScenario()
    {
        DpiCanvas().SizeChanged([this](auto&&, auto&&) { UpdateScaleText(); });
        DpiCanvas().InkPresenter().StrokeInput().StrokeStarted([this](auto&&, Windows::UI::Core::PointerEventArgs const& args)
        {
            auto p = args.CurrentPoint().Position();
            Log(Fmt(L"DPI: pen down at (%.1f, %.1f) [ink input space, expect DIPs]", p.X, p.Y));
        });
        DpiCanvas().InkPresenter().StrokesCollected([this](auto&&, InkStrokesCollectedEventArgs const& args)
        {
            auto cursor = CursorInDpiCanvas();
            double w = DpiCanvas().ActualWidth();
            double h = DpiCanvas().ActualHeight();
            for (auto const& stroke : args.Strokes())
            {
                auto r = stroke.BoundingRect();
                bool inside = r.X + r.Width <= w + 2 && r.Y + r.Height <= h + 2;
                Log(Fmt(L"DPI: stroke bounds (%.0f,%.0f) %.0fx%.0f; canvas %.0fx%.0f => %s", r.X, r.Y, r.Width, r.Height, w, h,
                    inside ? L"OK (DIPs)" : L"OUTSIDE canvas: strokes are not in DIPs"));

                // The stroke's last point must be where the pointer was released (in canvas DIPs). A ratio
                // other than 1 means ink input is not in DIPs (for example the ink root is scaled twice).
                auto points = stroke.GetInkPoints();
                if (points.Size() > 0)
                {
                    auto last = points.GetAt(points.Size() - 1).Position();
                    bool match = std::abs(last.X - cursor.X) <= 4 && std::abs(last.Y - cursor.Y) <= 4;
                    Log(Fmt(L"DPI: stroke ends at (%.0f,%.0f), pointer released at (%.0f,%.0f) DIPs => ", last.X, last.Y, cursor.X, cursor.Y) +
                        (match ? std::wstring(L"OK (ink input is in DIPs)")
                               : Fmt(L"MISMATCH x%.2f: ink input is not in DIPs", cursor.X != 0 ? last.X / cursor.X : 0.0f)));
                }
            }
        });
    }

    Point MainWindow::CursorInDpiCanvas()
    {
        POINT pt{};
        GetCursorPos(&pt);
        HWND top = GetAncestor(WindowFromPoint(pt), GA_ROOT);
        ScreenToClient(top, &pt);
        double scale = DpiCanvas().XamlRoot().RasterizationScale();
        auto origin = DpiCanvas().TransformToVisual(nullptr).TransformPoint({ 0, 0 });
        return { static_cast<float>(pt.x / scale - origin.X), static_cast<float>(pt.y / scale - origin.Y) };
    }

    void MainWindow::OnAddReferenceStroke(IInspectable const&, RoutedEventArgs const&)
    {
        double w = DpiCanvas().ActualWidth();
        double h = DpiCanvas().ActualHeight();
        DpiCanvas().InkPresenter().StrokeContainer().AddStroke(MakeLine(DpiCanvas().InkPresenter(), 4, 4, w - 4, h - 4));
        Log(Fmt(L"DPI: added a diagonal from (4,4) to (%.0f,%.0f) DIPs; it must end at the bottom-right corner.", w - 4, h - 4));
    }

    void MainWindow::OnClearDpi(IInspectable const&, RoutedEventArgs const&)
    {
        DpiCanvas().InkPresenter().StrokeContainer().Clear();
    }

    // ---- 2. Custom drying -------------------------------------------------------------------

    void MainWindow::SetUpCustomDryScenario()
    {
        auto presenter = DryCanvas().InkPresenter();
        m_synchronizer = presenter.ActivateCustomDrying();
        presenter.StrokesCollected({ this, &MainWindow::OnDryStrokesCollected });

        // With the toolbar eraser the presenter runs in Mode=None, so erasing is the app's job (as in UWP).
        presenter.UnprocessedInput().PointerPressed([this](auto&&, Windows::UI::Core::PointerEventArgs const& args)
        {
            EraseAt(args.CurrentPoint().Position());
        });
        presenter.UnprocessedInput().PointerMoved([this](auto&&, Windows::UI::Core::PointerEventArgs const& args)
        {
            if (args.CurrentPoint().IsInContact())
            {
                EraseAt(args.CurrentPoint().Position());
            }
        });
        Log(L"Custom dry: ActivateCustomDrying() succeeded.");
    }

    winrt::fire_and_forget MainWindow::OnDryStrokesCollected(InkPresenter, InkStrokesCollectedEventArgs)
    {
        auto strong = get_strong();
        auto strokes = m_synchronizer.BeginDry();
        for (auto const& stroke : strokes)
        {
            auto attributes = stroke.DrawingAttributes();
            XamlPolyline line;
            line.Stroke(SolidColorBrush(attributes.Color()));
            line.StrokeThickness(std::max(1.0f, attributes.Size().Width));
            line.StrokeLineJoin(PenLineJoin::Round);
            line.StrokeStartLineCap(PenLineCap::Round);
            line.StrokeEndLineCap(PenLineCap::Round);
            line.Opacity(attributes.DrawAsHighlighter() ? 0.5 : 1.0);
            for (auto const& point : stroke.GetInkPoints())
            {
                line.Points().Append(point.Position());
            }
            DryLayer().Children().Append(line);
            m_dryLines.push_back({ line, stroke.BoundingRect() });
        }

        // The delay widens the window between "app content ready" and EndDry. The wet ink must stay
        // visible until the app content is on screen: no blank frame either way.
        if (DelayEndDry().IsOn())
        {
            co_await Wait(100);
        }
        m_synchronizer.EndDry();
        Log(Fmt(L"Custom dry: dried %u stroke(s) into XAML (%zu total).", strokes.Size(), m_dryLines.size()));
    }

    void MainWindow::EraseAt(Point point)
    {
        for (int i = static_cast<int>(m_dryLines.size()) - 1; i >= 0; i--)
        {
            auto r = m_dryLines[i].Bounds;
            if (point.X >= r.X && point.X <= r.X + r.Width && point.Y >= r.Y && point.Y <= r.Y + r.Height)
            {
                uint32_t index;
                if (DryLayer().Children().IndexOf(m_dryLines[i].Line, index))
                {
                    DryLayer().Children().RemoveAt(index);
                }
                m_dryLines.erase(m_dryLines.begin() + i);
                Log(L"Custom dry: app erased a stroke via UnprocessedInput.");
            }
        }
    }

    void MainWindow::OnDryToolChanged(InkToolbar const& sender, IInspectable const&)
    {
        auto mode = DryCanvas().InkPresenter().InputProcessingConfiguration().Mode();
        std::wstring tool = sender.ActiveTool() ? ShortClassName(sender.ActiveTool()) : L"(none)";
        std::wstring verdict = tool.find(L"Eraser") != std::wstring::npos
            ? (mode == InkInputProcessingMode::None ? L"OK (None, app erases)" : L"BUG (expected None)") : L"";
        Log(L"Custom dry: tool " + tool + L" => Mode=" + ModeName(mode) + L" " + verdict);
    }

    void MainWindow::OnClearDry(IInspectable const&, RoutedEventArgs const&)
    {
        DryLayer().Children().Clear();
        m_dryLines.clear();
    }

    // ---- 3. Save / Load ---------------------------------------------------------------------

    void MainWindow::OnAddSaveStroke(IInspectable const&, RoutedEventArgs const&)
    {
        auto container = SaveCanvas().InkPresenter().StrokeContainer();
        double y = 20 + 15 * (container.GetStrokes().Size() % 10);
        container.AddStroke(MakeLine(SaveCanvas().InkPresenter(), 20, y, 200, y));
        Log(Fmt(L"Save: added a stroke; canvas now has %u.", container.GetStrokes().Size()));
    }

    winrt::fire_and_forget MainWindow::OnSave(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        co_await SaveAsync(false);
    }

    winrt::fire_and_forget MainWindow::OnSaveGif(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        co_await SaveAsync(true);
    }

    // %TEMP%\InkLab\<exe>-<engine>.isf|.gif, overwritten by each save (including auto-save).
    std::wstring MainWindow::SaveFilePath(bool gif)
    {
        return TempFolder() + ExeName() + L"-" + g_engineInUse + (gif ? L".gif" : L".isf");
    }

    IAsyncAction MainWindow::SaveAsync(bool gif)
    {
        if (m_saveInProgress)
        {
            co_return;
        }
        auto strong = get_strong();
        m_saveInProgress = true;
        try
        {
            auto container = SaveCanvas().InkPresenter().StrokeContainer();
            uint32_t count = container.GetStrokes().Size();
            InMemoryRandomAccessStream stream;
            if (gif)
            {
                co_await container.SaveAsync(stream, Inking::InkPersistenceFormat::GifWithEmbeddedIsf);
            }
            else
            {
                co_await container.SaveAsync(stream, Inking::InkPersistenceFormat::Isf);
            }
            uint32_t size = static_cast<uint32_t>(stream.Size());
            Buffer buffer(size);
            co_await stream.GetInputStreamAt(0).ReadAsync(buffer, size, InputStreamOptions::None);
            m_saved.assign(buffer.data(), buffer.data() + buffer.Length());
            m_hasSaved = true;
            m_savedCount = count;
            auto file = SaveFilePath(gif);
            WriteAllBytes(file, m_saved.data(), m_saved.size());
            Log(Fmt(L"Save: %u stroke(s), %zu bytes (%s) -> ", count, m_saved.size(), gif ? L"GIF+ISF" : L"ISF") + file);
        }
        catch (...)
        {
            auto code = to_hresult();
            Log(Fmt(L"Save FAILED 0x%08X ", static_cast<uint32_t>(code)) + std::wstring(to_message()));
        }
        m_saveInProgress = false;
    }

    winrt::fire_and_forget MainWindow::OnLoad(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        if (!m_hasSaved)
        {
            Log(L"Load: save something first.");
            co_return;
        }
        try
        {
            auto container = SaveCanvas().InkPresenter().StrokeContainer();
            uint32_t before = container.GetStrokes().Size();
            InMemoryRandomAccessStream stream;
            Buffer buffer(static_cast<uint32_t>(m_saved.size()));
            memcpy(buffer.data(), m_saved.data(), m_saved.size());
            buffer.Length(static_cast<uint32_t>(m_saved.size()));
            co_await stream.WriteAsync(buffer);
            co_await container.LoadAsync(stream.GetInputStreamAt(0));
            uint32_t after = container.GetStrokes().Size();
            Log(Fmt(L"Load: %u before, %u after, %u saved => %s", before, after, m_savedCount, after == m_savedCount ? L"OK (replaced)" : L"BUG (appended)"));
        }
        catch (...)
        {
            auto code = to_hresult();
            Log(Fmt(L"Load FAILED 0x%08X ", static_cast<uint32_t>(code)) + std::wstring(to_message()));
        }
    }

    void MainWindow::OnSaveLoopToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (SaveLoop().IsOn())
        {
            if (!m_saveTimer)
            {
                m_saveTimer = m_dispatcher.CreateTimer();
                m_saveTimer.Interval(250ms);
            }
            m_saveTick = m_saveTimer.Tick([this](auto&&, auto&&) { SaveAsync(false); });
            m_saveTimer.Start();
        }
        else if (m_saveTimer)
        {
            m_saveTimer.Stop();
            m_saveTimer.Tick(m_saveTick);
        }
    }

    void MainWindow::OnClearSave(IInspectable const&, RoutedEventArgs const&)
    {
        SaveCanvas().InkPresenter().StrokeContainer().Clear();
    }

    // Unpackaged app: the pickers need the window handle before they can be shown.
    void MainWindow::InitPicker(IInspectable const& picker)
    {
        HWND hwnd{};
        check_hresult(this->m_inner.as<::IWindowNative>()->get_WindowHandle(&hwnd));
        check_hresult(picker.as<::IInitializeWithWindow>()->Initialize(hwnd));
    }

    winrt::fire_and_forget MainWindow::OnSaveFile(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        co_await SaveToFileAsync(false);
    }

    winrt::fire_and_forget MainWindow::OnSaveFileGif(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        co_await SaveToFileAsync(true);
    }

    IAsyncAction MainWindow::SaveToFileAsync(bool gif)
    {
        auto strong = get_strong();
        try
        {
            auto container = SaveCanvas().InkPresenter().StrokeContainer();
            if (container.GetStrokes().Size() == 0)
            {
                Log(L"Save to file: nothing to save - draw something first.");
                co_return;
            }
            Pickers::FileSavePicker picker;
            InitPicker(picker);
            picker.SuggestedStartLocation(Pickers::PickerLocationId::Desktop);
            picker.SuggestedFileName(L"ink");
            picker.FileTypeChoices().Insert(gif ? L"GIF with embedded ink" : L"Ink Serialized Format",
                single_threaded_vector<hstring>({ gif ? L".gif" : L".isf" }));
            auto file = co_await picker.PickSaveFileAsync();
            if (!file)
            {
                Log(L"Save to file: cancelled.");
                co_return;
            }
            auto stream = co_await file.OpenAsync(FileAccessMode::ReadWrite);
            stream.Size(0);
            if (gif)
            {
                co_await container.SaveAsync(stream.GetOutputStreamAt(0), Inking::InkPersistenceFormat::GifWithEmbeddedIsf);
            }
            else
            {
                co_await container.SaveAsync(stream.GetOutputStreamAt(0));
            }
            stream.Close();
            LastFileText().Text(L"Last saved: " + file.Path());
            Log(Fmt(L"Save to file: %u stroke(s) -> ", container.GetStrokes().Size()) + std::wstring(file.Path()));
        }
        catch (...)
        {
            auto code = to_hresult();
            Log(Fmt(L"Save to file FAILED 0x%08X ", static_cast<uint32_t>(code)) + std::wstring(to_message()));
        }
    }

    winrt::fire_and_forget MainWindow::OnOpenFile(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        try
        {
            Pickers::FileOpenPicker picker;
            InitPicker(picker);
            picker.SuggestedStartLocation(Pickers::PickerLocationId::Desktop);
            picker.FileTypeFilter().Append(L".isf");
            picker.FileTypeFilter().Append(L".gif");
            auto file = co_await picker.PickSingleFileAsync();
            if (!file)
            {
                Log(L"Open file: cancelled.");
                co_return;
            }
            auto stream = co_await file.OpenAsync(FileAccessMode::Read);
            co_await SaveCanvas().InkPresenter().StrokeContainer().LoadAsync(stream);
            stream.Close();
            LastFileText().Text(L"Last opened: " + file.Path());
            Log(Fmt(L"Open file: %u stroke(s) from ", SaveCanvas().InkPresenter().StrokeContainer().GetStrokes().Size()) + std::wstring(file.Path()));
        }
        catch (...)
        {
            auto code = to_hresult();
            Log(Fmt(L"Open file FAILED 0x%08X ", static_cast<uint32_t>(code)) + std::wstring(to_message()));
        }
    }

    // ---- 4. Lifetime / re-parent ------------------------------------------------------------

    void MainWindow::OnCreateCanvas(IInspectable const&, RoutedEventArgs const&)
    {
        if (m_lifetimeCanvas)
        {
            Log(L"Lifetime: a canvas already exists.");
            return;
        }
        m_lifetimeCanvas = NewCanvas();
        m_lifetimeCanvas.InkPresenter().StrokesCollected([this](auto&&, auto&&) { Log(L"Lifetime: stroke collected on " + DescribeHost() + L"."); });
        HostLeft().Child(m_lifetimeCanvas);
        Log(L"Lifetime: canvas created in the left host. Draw on it, then move it.");
    }

    std::wstring MainWindow::DescribeHost()
    {
        if (!m_lifetimeCanvas) { return L"(none)"; }
        if (Same(HostLeft().Child(), m_lifetimeCanvas)) { return L"left host"; }
        if (Same(HostRight().Child(), m_lifetimeCanvas)) { return L"right host"; }
        return L"second window";
    }

    void MainWindow::DetachLifetimeCanvas()
    {
        if (!m_lifetimeCanvas) { return; }
        if (Same(HostLeft().Child(), m_lifetimeCanvas)) { HostLeft().Child(nullptr); }
        if (Same(HostRight().Child(), m_lifetimeCanvas)) { HostRight().Child(nullptr); }
        if (m_secondWindow)
        {
            if (auto border = m_secondWindow.Content().try_as<Border>(); border && Same(border.Child(), m_lifetimeCanvas))
            {
                border.Child(nullptr);
            }
        }
    }

    void MainWindow::OnMoveCanvas(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_lifetimeCanvas) { Log(L"Lifetime: create a canvas first."); return; }
        bool toRight = !Same(HostRight().Child(), m_lifetimeCanvas);
        DetachLifetimeCanvas();
        (toRight ? HostRight() : HostLeft()).Child(m_lifetimeCanvas);
        Log(L"Lifetime: moved to " + DescribeHost() + Fmt(L"; strokes=%u. Ink must still render and accept input.",
            m_lifetimeCanvas.InkPresenter().StrokeContainer().GetStrokes().Size()));
    }

    void MainWindow::OnMoveToSecondWindow(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_lifetimeCanvas) { Log(L"Lifetime: create a canvas first."); return; }
        if (!m_secondWindow)
        {
            XamlWindow window;
            window.Title(L"InkLab - second XamlRoot");
            Border border;
            border.Background(SolidColorBrush(Microsoft::UI::Colors::White()));
            window.Content(border);
            window.Closed([this](auto&&, auto&&)
            {
                if (m_secondWindow)
                {
                    auto border = m_secondWindow.Content().try_as<Border>();
                    if (border && m_lifetimeCanvas && Same(border.Child(), m_lifetimeCanvas))
                    {
                        border.Child(nullptr);
                        m_lifetimeCanvas = nullptr;
                        Log(L"Lifetime: second window closed with the canvas in it (canvas released).");
                    }
                }
                m_secondWindow = nullptr;
            });
            m_secondWindow = window;
            window.Activate();
        }
        DetachLifetimeCanvas();
        try
        {
            m_secondWindow.Content().as<Border>().Child(m_lifetimeCanvas);
            Log(L"Lifetime: moved to a second window (new XamlRoot and HWND). Draw there; move back with 'Move left/right'.");
        }
        catch (...)
        {
            auto code = to_hresult();
            Log(Fmt(L"Lifetime: move to second window failed 0x%08X ", static_cast<uint32_t>(code)) + std::wstring(to_message()));
        }
    }

    void MainWindow::OnRemoveCanvas(IInspectable const&, RoutedEventArgs const&)
    {
        DetachLifetimeCanvas();
        m_lifetimeCanvas = nullptr;
        Log(L"Lifetime: canvas removed and released.");
    }

    winrt::fire_and_forget MainWindow::OnStress(IInspectable sender, RoutedEventArgs)
    {
        auto strong = get_strong();
        auto button = sender.as<Button>();
        button.IsEnabled(false);
        try
        {
            for (int i = 0; i < 50; i++)
            {
                auto canvas = NewCanvas();
                auto host = i % 2 == 0 ? HostLeft() : HostRight();
                auto other = i % 2 == 0 ? HostRight() : HostLeft();
                host.Child(canvas);
                co_await Wait(i % 5 == 0 ? 60 : 16);
                if (i % 3 == 0)
                {
                    // Re-parent before destroying to exercise detach/re-attach ordering on the ink queue.
                    host.Child(nullptr);
                    other.Child(canvas);
                    co_await Wait(16);
                    other.Child(nullptr);
                }
                else
                {
                    host.Child(nullptr);
                }
            }
            Log(L"Lifetime: 50 add/re-parent/remove cycles completed without a crash.");
        }
        catch (...)
        {
            auto code = to_hresult();
            Log(Fmt(L"Lifetime: stress FAILED 0x%08X ", static_cast<uint32_t>(code)) + std::wstring(to_message()));
        }
        button.IsEnabled(true);
    }

    winrt::fire_and_forget MainWindow::OnUseOrphanPresenter(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        auto canvas = NewCanvas();
        HostRight().Child(canvas);
        co_await Wait(100);
        auto presenter = canvas.InkPresenter();
        HostRight().Child(nullptr);
        canvas = nullptr;
        co_await Wait(150);
        try
        {
            uint32_t count = presenter.StrokeContainer().GetStrokes().Size();
            Log(Fmt(L"Lifetime: orphan presenter still answered (%u strokes); the canvas is still alive (the proxy may be keeping it).", count));
        }
        catch (hresult_error const& ex)
        {
            if (ex.code() == RO_E_CLOSED_HR)
            {
                Log(L"Lifetime: orphan presenter threw RO_E_CLOSED => OK (presenter shut down with its canvas).");
            }
            else
            {
                Log(Fmt(L"Lifetime: orphan presenter threw 0x%08X ", static_cast<uint32_t>(ex.code())) + std::wstring(ex.message()));
            }
        }
    }

    // Unloaded then Loaded again in the same parent: the presenter must survive with its strokes.
    winrt::fire_and_forget MainWindow::OnReloadCanvas(IInspectable, RoutedEventArgs)
    {
        auto strong = get_strong();
        if (!m_lifetimeCanvas) { Log(L"Lifetime: create a canvas first."); co_return; }
        auto canvas = m_lifetimeCanvas;
        auto host = Same(HostRight().Child(), canvas) ? HostRight() : HostLeft();
        if (!Same(host.Child(), canvas)) { Log(L"Lifetime: the canvas is not in this window."); co_return; }
        auto unloaded = std::make_shared<int>(0);
        auto loaded = std::make_shared<int>(0);
        auto unloadedToken = canvas.Unloaded([unloaded](auto&&, auto&&) { (*unloaded)++; });
        auto loadedToken = canvas.Loaded([loaded](auto&&, auto&&) { (*loaded)++; });
        uint32_t before = canvas.InkPresenter().StrokeContainer().GetStrokes().Size();
        host.Child(nullptr);
        co_await Wait(100);
        host.Child(canvas);
        co_await Wait(100);
        canvas.Unloaded(unloadedToken);
        canvas.Loaded(loadedToken);
        uint32_t after = canvas.InkPresenter().StrokeContainer().GetStrokes().Size();
        Log(Fmt(L"Lifetime: Unloaded x%d, Loaded x%d; strokes %u -> %u => %s. Draw again: input must still work.",
            *unloaded, *loaded, before, after, after == before ? L"OK" : L"BUG (strokes lost)"));
    }

    void MainWindow::OnCollapseCanvas(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_lifetimeCanvas) { Log(L"Lifetime: create a canvas first."); return; }
        bool collapse = m_lifetimeCanvas.Visibility() == Visibility::Visible;
        m_lifetimeCanvas.Visibility(collapse ? Visibility::Collapsed : Visibility::Visible);
        Log(Fmt(L"Lifetime: canvas Visibility=%s. Collapsed ink must not render or take input; Visible restores both.", collapse ? L"Collapsed" : L"Visible"));
    }

    // A separate window with its own toolbar and canvas; any number can be open at once.
    void MainWindow::OnNewInkWindow(IInspectable const&, RoutedEventArgs const&)
    {
        OpenInkWindow();
    }

    XamlWindow MainWindow::OpenInkWindow()
    {
        auto canvas = NewCanvas();
        InkToolbar toolbar;
        toolbar.TargetInkCanvas(canvas);
        Grid grid;
        grid.Background(SolidColorBrush(Microsoft::UI::Colors::White()));
        RowDefinition autoRow;
        autoRow.Height(GridLengthHelper::Auto());
        grid.RowDefinitions().Append(autoRow);
        grid.RowDefinitions().Append(RowDefinition());
        Grid::SetRow(canvas, 1);
        grid.Children().Append(toolbar);
        grid.Children().Append(canvas);
        XamlWindow window;
        std::wstring title = Fmt(L"InkLab - ink window %zu [", m_inkWindows.size() + 1) + g_engineInUse + L"]";
        window.Title(title);
        window.Content(grid);
        m_inkWindows.push_back(window);
        window.Closed([this](IInspectable const& sender, auto&&)
        {
            std::erase_if(m_inkWindows, [&](auto const& w) { return Same(w, sender); });
        });
        canvas.InkPresenter().StrokesCollected([this, title](auto&&, InkStrokesCollectedEventArgs const& args)
        {
            Log(Fmt(L"Lifetime: %u stroke(s) collected in '", args.Strokes().Size()) + title + L"'.");
        });
        window.Activate();
        Log(L"Lifetime: opened '" + title + L"'. Ink in each window must work independently; close them in any order.");
        return window;
    }
}
