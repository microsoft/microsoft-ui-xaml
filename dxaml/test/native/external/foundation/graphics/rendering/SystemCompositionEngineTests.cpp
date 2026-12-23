// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SystemCompositionEngineTests.h"
#include <XamlTailored.h>
#include "FileLoader.h"
#include <wrl.h>
#if defined(DBG) && defined(MUX_PRERELEASE)
#include "..\..\..\..\..\..\..\controls\dev\InkCanvas\IInkCanvasTestHooks.h"
#include <future>
#endif

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

Platform::String^ SystemCompositionEngineTests::GetResourcesPath() const
{
    // Reuse the CompNodeTests resources
    return GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\rendering\\";
}

bool SystemCompositionEngineTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool SystemCompositionEngineTests::ClassCleanup()
{
    return true;
}

bool SystemCompositionEngineTests::TestSetup()
{
    // The focused tests mirror the existing CompNode master-backed flow while
    // the WPF host selects the system composition engine before XAML initialization.
    test_infra::TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool SystemCompositionEngineTests::TestCleanup()
{
    test_infra::TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void SystemCompositionEngineTests::CompNode1WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode1.xaml");
}

void SystemCompositionEngineTests::CompNode2WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode2.xaml");
}

void SystemCompositionEngineTests::CompNode3WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode3.xaml");
}

void SystemCompositionEngineTests::CompNode4WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode4.xaml");
}

void SystemCompositionEngineTests::CompNode5WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode5.xaml");
}

void SystemCompositionEngineTests::CompNode6WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode6.xaml");
}

void SystemCompositionEngineTests::CompNode7WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode7.xaml");
}

void SystemCompositionEngineTests::CompNode8WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode8.xaml");
}

void SystemCompositionEngineTests::CompNode9WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode9.xaml");
}

void SystemCompositionEngineTests::CompNode10WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode10.xaml");
}

void SystemCompositionEngineTests::CompNode11WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode11.xaml");
}

void SystemCompositionEngineTests::CompNode12WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(
        L"CompNode12.xaml",
        false /* waitForIdle */);
}

void SystemCompositionEngineTests::CompNode13WUCWithMockDComp()
{
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    LoadAndVerifyWithMockDComp(L"CompNode13.xaml");
}

void SystemCompositionEngineTests::LoadAndVerifyWithMockDComp(
    Platform::String^ markupFile,
    bool waitForIdle)
{
    auto wh = TestServices::WindowHelper;
    auto u = TestServices::Utilities;

    WUCRenderingScopeGuard wuc(
        DCompRendering::WUCCompleteSynchronousCompTree);

    wh->SetWindowSizeOverride(wf::Size(400, 400));

    StackPanel^ root = safe_cast<StackPanel^>(
        LoadXamlFileOnUIThread(GetResourcesPath() + markupFile));
    RunOnUIThread([&]()
    {
        wh->WindowContent = root;
    });
    if (waitForIdle)
    {
        wh->WaitForIdle();
    }
    else
    {
        wh->SynchronouslyTickUIThread(3);
    }

    MockDComp::IMockDCompDevice^ mockDevice = wh->MockDCompDevice;
    VERIFY_IS_NOT_NULL(
        mockDevice,
        L"XAML's DComp device does not implement IMockDCompDevice with the system composition engine");

    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
}

void SystemCompositionEngineTests::VerifySystemEngineEquivalent()
{
    // System composition engine selection leaves process-lifetime allocations that are
    // already exempted by the render methods in this class.
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();
    VerifySystemEngineEquivalentImpl();
}

void SystemCompositionEngineTests::VerifySystemEngineEquivalentImpl()
{
    // CompositionEngine::GetForSystemEngine returns the underlying system object
    // for a Microsoft.UI.Composition object. A Windows.UI.Composition.Compositor
    // result verifies that XAML is using the system composition engine rather than
    // the default in-process composition engine.
    auto wh = TestServices::WindowHelper;

    WUCRenderingScopeGuard wuc(
        DCompRendering::WUCCompleteSynchronousCompTree,
        /*resizeWindow*/true,
        /*injectMockDComp*/false,
        /*resetDevice*/false,
        /*resetWindowContent*/false);

    StackPanel^ root = safe_cast<StackPanel^>(LoadXamlFileOnUIThread(GetResourcesPath() + L"CompNode1.xaml"));
    RunOnUIThread([&]()
    {
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        auto visual = Microsoft::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(root);
        auto compositor = visual->Compositor;

        // Step 1: public API - get the selected compositor's system-engine equivalent.
        // Returns null only if the system engine was never set or the object has no system equivalent.
        Platform::Object^ systemObject = Microsoft::UI::Composition::CompositionEngine::GetForSystemEngine(compositor);
        VERIFY_IS_NOT_NULL(
            systemObject,
            L"CompositionEngine::GetForSystemEngine returned null - the system composition engine is not active");

        // Step 2: verify the underlying system object identifies itself as Windows.UI.Composition.Compositor.
        // This is the conclusive system composition engine signal.
        IInspectable* systemInspectable = reinterpret_cast<IInspectable*>(systemObject);
        wil::unique_hstring runtimeClassName;
        VERIFY_SUCCEEDED(systemInspectable->GetRuntimeClassName(runtimeClassName.put()));
        UINT32 length = 0;
        PCWSTR runtimeClassNameRaw = WindowsGetStringRawBuffer(runtimeClassName.get(), &length);
        WEX::Logging::Log::Comment(WEX::Common::String().Format(L"System-engine object class name: '%s'", runtimeClassNameRaw));
        VERIFY_ARE_EQUAL(
            std::wstring(L"Windows.UI.Composition.Compositor"),
            std::wstring(runtimeClassNameRaw, length),
            L"System-engine object is not Windows.UI.Composition.Compositor - system composition engine routing is not active");
    });
}

#if defined(DBG) && defined(MUX_PRERELEASE)
namespace
{
    constexpr COLORREF red = RGB(255, 0, 0);
    constexpr COLORREF blue = RGB(0, 0, 255);
    constexpr COLORREF white = RGB(255, 255, 255);

    // RenderTargetBitmap cannot see DirectInk's private device. Sample only points owned by
    // the foreground test window, at 25% and 75% of the horizontal pen gesture.
    struct StrokeProbe
    {
        HWND window{};
        POINT start{}, end{};

        bool Owns(POINT point) const
        {
            DWORD pid = 0;
            const auto target = ::WindowFromPoint(point);
            return window && target && ::GetWindowThreadProcessId(target, &pid) && pid == ::GetCurrentProcessId()
                && ::GetAncestor(target, GA_ROOT) == window && ::GetForegroundWindow() == window;
        }

        COLORREF Read(int percent) const
        {
            const POINT point{ start.x + (end.x - start.x) * percent / 100, start.y };
            if (!Owns(point))
            {
                return CLR_INVALID;
            }
            auto dc = ::GetDC(nullptr);
            if (!dc)
            {
                return CLR_INVALID;
            }
            const auto color = ::GetPixel(dc, point.x, point.y);
            ::ReleaseDC(nullptr, dc);
            return color;
        }

        bool WaitFor(int percent, COLORREF expected, COLORREF allowedWhileWaiting = CLR_INVALID) const
        {
            const auto until = ::GetTickCount64() + 3000;
            do
            {
                const auto color = Read(percent);
                if (color == expected || color == CLR_INVALID || (allowedWhileWaiting != CLR_INVALID && color != allowedWhileWaiting))
                {
                    return color == expected;
                }
                ::Sleep(1);
            } while (::GetTickCount64() < until);
            return false;
        }
    };

    Microsoft::WRL::ComPtr<IInkCanvasTestHooks> InkHooks(InkCanvas^ canvas)
    {
        Microsoft::WRL::ComPtr<IInkCanvasTestHooks> hooks;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(canvas)->QueryInterface(IID_PPV_ARGS(&hooks)));
        return hooks;
    }

    StrokeProbe DrawStroke(InkCanvas^ canvas, int distance, Event& collected)
    {
        auto wh = TestServices::WindowHelper;
        wh->WaitForIdle();
        if (!wh->IsFocusedWindow)
        {
            wh->RestoreForegroundWindow();
            wh->WaitForIdle();
        }

        StrokeProbe probe;
        RunOnUIThread([&]()
        {
            auto visual = xaml_hosting::ElementCompositionPreview::GetElementVisual(canvas);
            auto system = Microsoft::UI::Composition::CompositionEngine::GetForSystemEngine(visual->Compositor);
            VERIFY_IS_NOT_NULL(dynamic_cast<::Windows::UI::Composition::Compositor^>(system));
            VERIFY_IS_NOT_NULL(xaml_hosting::ElementCompositionPreview::GetElementChildVisual(canvas));
            BOOL attached = FALSE;
            VERIFY_SUCCEEDED(InkHooks(canvas)->IsSharedVisualAttached(&attached));
            VERIFY_IS_TRUE(!!attached, L"Expected shared handle, both endpoints and ink root, not the external fallback.");

            auto transform = canvas->TransformToVisual(nullptr);
            const auto centerX = static_cast<float>(canvas->ActualWidth / 2);
            const auto centerY = static_cast<float>(canvas->ActualHeight / 2);
            auto screenPoint = [&](float offset)
            {
                auto point = wh->ConvertToPhysicalDisplayLocation(transform->TransformPoint(wf::Point(centerX + offset, centerY)));
                return POINT{ static_cast<LONG>(point.X), static_cast<LONG>(point.Y) };
            };
            probe.start = screenPoint(0);
            probe.end = screenPoint(static_cast<float>(distance));
            probe.window = ::GetAncestor(reinterpret_cast<HWND>(wh->GetElementInputWindow(canvas)), GA_ROOT);
        });
        VERIFY_IS_TRUE(probe.WaitFor(25, white) && probe.WaitFor(75, white), L"Expected an empty stroke lane");
        for (int offset = 0; offset <= 100; ++offset)
        {
            POINT point{ probe.start.x + (probe.end.x - probe.start.x) * offset / 100, probe.start.y };
            WEX::Common::Throw::IfFalse(probe.Owns(point), E_FAIL, L"Pen path must be in the foreground test window");
        }

        // The test host's pen RPC is synchronous. Require a partial stroke while the pen moves,
        // rather than mistaking a collection callback or the final dry image for live wet ink.
        const auto start = ::GetTickCount64();
        auto wet = std::async(std::launch::async, [probe, start]()
        {
            const bool visible = probe.WaitFor(25, red);
            const auto elapsed = ::GetTickCount64() - start;
            return std::make_pair(visible && probe.Read(75) == white, elapsed);
        });
        TestServices::InputHelper->PenStrokeFromCenter(canvas, distance, 0, 0.2);
        const auto observation = wet.get();
        VERIFY_IS_TRUE(observation.first, L"Expected progressive wet ink on the shared visual");
        VERIFY_IS_TRUE(probe.WaitFor(75, red), L"Expected ink near the end of the stroke");
        collected.WaitFor(std::chrono::seconds(5));
        LOG_OUTPUT(L"Shared visual: first quarter of stroke visible %llu ms after starting the pen gesture.", observation.second);
        wh->WaitForIdle();
        return probe;
    }

    void VerifyInk(bool customDry)
    {
        wil::unique_hmodule dcomp(::LoadLibraryExW(L"dcomp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
        if (!dcomp || !::GetProcAddress(dcomp.get(), "DCompositionCreateSharedVisualHandle"))
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Blocked, L"This worker does not expose DCompositionCreateSharedVisualHandle.");
            return;
        }

        auto wh = TestServices::WindowHelper;
        VERIFY_IS_NULL(wh->MockDCompDevice);
        wh->SetWindowSizeOverride(wf::Size(400, 300));
        Grid^ root = nullptr;
        InkCanvas^ canvas = nullptr;
        InkSynchronizer^ sync = nullptr;
        auto collected = std::make_shared<Event>();
        wf::EventRegistrationToken token{};
        RunOnUIThread([&]()
        {
            root = ref new Grid();
            root->Width = 320;
            root->Height = 180;
            root->Background = ref new Media::SolidColorBrush(mu::Colors::White);
            canvas = ref new InkCanvas();
            VERIFY_SUCCEEDED(InkHooks(canvas)->BypassXamlDevice());
            auto presenter = canvas->InkPresenter;
            presenter->InputDeviceTypes = ::Windows::UI::Core::CoreInputDeviceTypes::Pen;
            auto attributes = presenter->CopyDefaultDrawingAttributes();
            attributes->Color = mu::Colors::Red;
            attributes->Size = wf::Size(12, 12);
            attributes->IgnorePressure = true;
            presenter->UpdateDefaultDrawingAttributes(attributes);
            if (customDry)
            {
                sync = presenter->ActivateCustomDrying();
            }
            token = presenter->StrokesCollected += ref new wf::TypedEventHandler<InkPresenter^, InkStrokesCollectedEventArgs^>(
                [collected](InkPresenter^, InkStrokesCollectedEventArgs^ args)
                {
                    for (unsigned int i = 0; i < args->Strokes->Size; ++i)
                    {
                        collected->Set();
                    }
                });
            root->Children->Append(canvas);
            wh->WindowContent = root;
        });
        auto cleanup = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                if (canvas)
                {
                    canvas->InkPresenter->StrokesCollected -= token;
                }
                wh->WindowContent = nullptr;
            });
        });

        auto first = DrawStroke(canvas, 100, *collected);
        if (customDry)
        {
            // Arm the observer while wet ink is still visible. A white sample before blue is a gap.
            std::promise<COLORREF> armed;
            auto handoff = std::async(std::launch::async, [first, &armed]()
            {
                armed.set_value(first.Read(25));
                return first.WaitFor(25, blue, red);
            });
            VERIFY_ARE_EQUAL(red, armed.get_future().get());
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, collected->TimesFired());
                auto strokes = sync->BeginDry();
                VERIFY_ARE_EQUAL(1u, strokes->Size);
                auto line = ref new Shapes::Polyline();
                line->Points = ref new Media::PointCollection();
                line->Stroke = ref new Media::SolidColorBrush(mu::Colors::Blue);
                line->StrokeThickness = 6;
                auto points = strokes->GetAt(0)->GetInkPoints();
                for (unsigned int i = 0; i < points->Size; ++i)
                {
                    line->Points->Append(points->GetAt(i)->Position);
                }
                root->Children->InsertAt(0, line);
                sync->EndDry();
            });
            VERIFY_IS_TRUE(handoff.get(), L"Wet ink should give way to dry ink without a sampled gap");
            wh->WaitForIdle();
            VERIFY_ARE_EQUAL(blue, first.Read(25));
            VERIFY_ARE_EQUAL(blue, first.Read(75), L"No residual wet ink");
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, collected->TimesFired());
                VERIFY_ARE_EQUAL(2u, root->Children->Size);
            });
        }
        else
        {
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(1, collected->TimesFired());
                VERIFY_ARE_EQUAL(1u, canvas->InkPresenter->StrokeContainer->GetStrokes()->Size);
                root->Children->RemoveAt(0);
            });
            wh->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(canvas->IsLoaded);
                VERIFY_IS_NULL(xaml_hosting::ElementCompositionPreview::GetElementChildVisual(canvas));
                BOOL attached = TRUE;
                VERIFY_SUCCEEDED(InkHooks(canvas)->IsSharedVisualAttached(&attached));
                VERIFY_IS_FALSE(!!attached);
            });
            VERIFY_IS_TRUE(first.WaitFor(25, white) && first.WaitFor(75, white), L"Detached ink should disappear");
            RunOnUIThread([&]() { root->Children->Append(canvas); });
            auto second = DrawStroke(canvas, -100, *collected);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(2, collected->TimesFired());
                VERIFY_ARE_EQUAL(2u, canvas->InkPresenter->StrokeContainer->GetStrokes()->Size);
            });
            VERIFY_ARE_EQUAL(red, first.Read(75), L"Reattached canvas should retain the old stroke");
            VERIFY_ARE_EQUAL(red, second.Read(75), L"Reattached canvas should show the new stroke");
        }
    }
}

void SystemCompositionEngineTests::InkCanvasSharedVisualInksAfterReattach()
{
    VerifyInk(false);
}

void SystemCompositionEngineTests::InkCanvasSharedVisualCustomDrying()
{
    VerifyInk(true);
}
#endif

} } } } } }
