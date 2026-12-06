// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlCoreHostingCoverageTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <DisableErrorReportingScopeGuard.h>
#include <HostingCoverageTestHelpers.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <UIAutomation.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <thread>
#include <tuple>

#ifdef BUILD_WINDOWS
    #error "BUILD_WINDOWS must not be defined."
#endif
#include <Microsoft.UI.Interop.h>
#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

namespace
{
    const wchar_t c_islandWindowClassName[] = L"XamlCoreHostingCoverageTests_IslandParent";
    const wchar_t c_rectangleClassName[] = L"Microsoft.UI.Xaml.Shapes.Rectangle";
    const wchar_t c_peerName[] = L"CoreProv";

    // The C++/CX Rect constructor rejects negative sizes, so build rects field by field.
    wf::Rect MakeRect(float x, float y, float width, float height)
    {
        wf::Rect rect;
        rect.X = x;
        rect.Y = y;
        rect.Width = width;
        rect.Height = height;
        return rect;
    }

    wf::Rect ToScreenLogical(const RECT& screenPhysical, float scale)
    {
        return MakeRect(
            screenPhysical.left / scale,
            screenPhysical.top / scale,
            (screenPhysical.right - screenPhysical.left) / scale,
            (screenPhysical.bottom - screenPhysical.top) / scale);
    }

    // Client DIPs of an island whose top-left corner is at islandOrigin (screen pixels).
    wf::Rect ToClientLogical(const RECT& screenPhysical, const POINT& islandOrigin, float scale)
    {
        wf::Rect rect = ToScreenLogical(screenPhysical, scale);
        rect.X -= islandOrigin.x / scale;
        rect.Y -= islandOrigin.y / scale;
        return rect;
    }

    float OverlapLength(float start1, float length1, float start2, float length2)
    {
        return (std::min)(start1 + length1, start2 + length2) - (std::max)(start1, start2);
    }

    // Height of the part of the input pane that lies inside the area, or 0 when they do not overlap.
    float OverlapHeight(const wf::Rect& area, const wf::Rect& inputPane)
    {
        const float width = OverlapLength(area.X, area.Width, inputPane.X, inputPane.Width);
        const float height = OverlapLength(area.Y, area.Height, inputPane.Y, inputPane.Height);
        return (width > 0.0f && height > 0.0f) ? height : 0.0f;
    }

    void LogRect(const wchar_t* what, const wf::Rect& rect)
    {
        LOG_OUTPUT(L"%s: X=%f Y=%f Width=%f Height=%f", what, rect.X, rect.Y, rect.Width, rect.Height);
    }

    void VerifyNear(float expected, float actual, const wchar_t* what)
    {
        if (std::fabs(expected - actual) > 0.05f)
        {
            LOG_OUTPUT(L"%s: expected %f, actual %f", what, expected, actual);
        }
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs(expected - actual), 0.05f, what);
    }

    void VerifyRectNear(const wf::Rect& expected, const wf::Rect& actual, const wchar_t* what)
    {
        LogRect(L"  expected", expected);
        LogRect(L"  actual", actual);
        VerifyNear(expected.X, actual.X, what);
        VerifyNear(expected.Y, actual.Y, what);
        VerifyNear(expected.Width, actual.Width, what);
        VerifyNear(expected.Height, actual.Height, what);
    }

    void VerifyRectEquals(const wf::Rect& expected, const wf::Rect& actual)
    {
        VERIFY_ARE_EQUAL(expected.X, actual.X);
        VERIFY_ARE_EQUAL(expected.Y, actual.Y);
        VERIFY_ARE_EQUAL(expected.Width, actual.Width);
        VERIFY_ARE_EQUAL(expected.Height, actual.Height);
    }

    struct MonitorBoundsQuery
    {
        wf::Rect available;
        wf::Point screenOffset;
        wf::Point targetScreenPhysical;
        wf::Rect inputPaneOcclusion;
    };

    // Calls DXamlCore::CalculateAvailableMonitorRect through the test hook with every out-value requested. The
    // out-values start as sentinels, so one the product does not write is detected.
    MonitorBoundsQuery QueryMonitorBounds(xaml::UIElement^ element, wf::Point targetClientLogical)
    {
        MonitorBoundsQuery query;
        query.available = MakeRect(-7.0f, -7.0f, 7777.0f, 7777.0f);
        query.screenOffset = wf::Point(-7.0f, -7.0f);
        query.targetScreenPhysical = wf::Point(-7.0f, -7.0f);
        query.inputPaneOcclusion = MakeRect(-7.0f, -7.0f, 7777.0f, 7777.0f);

        test_infra::TestServices::WindowHelper->GetAvailableMonitorBounds(
            element,
            targetClientLogical,
            &query.available,
            &query.screenOffset,
            &query.targetScreenPhysical,
            &query.inputPaneOcclusion);

        LogRect(L"available", query.available);
        LOG_OUTPUT(L"screenOffset=(%f, %f) targetScreenPhysical=(%f, %f)",
            query.screenOffset.X, query.screenOffset.Y, query.targetScreenPhysical.X, query.targetScreenPhysical.Y);
        LogRect(L"inputPaneOcclusion", query.inputPaneOcclusion);
        return query;
    }

    // A top-level window with a DesktopWindowXamlSource. It must be created, used and closed on the TestServices UI
    // thread: the CalculateAvailableMonitorRect test hook runs on that thread's Xaml core.
    struct HostedIsland
    {
        bool registeredWindowClass = false;
        HWND parentWindow = nullptr;
        xaml_hosting::DesktopWindowXamlSource^ source;
        xaml_controls::Grid^ root;
    };

    void CreateHostedIsland(HostedIsland& island, const std::shared_ptr<Event>& loaded)
    {
        WNDCLASSEXW windowClass = {};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = ::DefWindowProcW;
        windowClass.lpszClassName = c_islandWindowClassName;
        island.registeredWindowClass = ::RegisterClassExW(&windowClass) != 0;
        VERIFY_IS_TRUE(island.registeredWindowClass || ::GetLastError() == ERROR_CLASS_ALREADY_EXISTS);

        // A non-activating popup, so the test host window keeps the foreground.
        island.parentWindow = ::CreateWindowExW(
            WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            c_islandWindowClassName,
            L"XamlCoreHostingCoverageTests island",
            WS_POPUP,
            100, 100, 400, 300,
            nullptr, nullptr, nullptr, nullptr);
        VERIFY_IS_NOT_NULL(island.parentWindow);
        if (!island.parentWindow)
        {
            return;
        }
        ::ShowWindow(island.parentWindow, SW_SHOWNOACTIVATE);

        ::ABI::Microsoft::UI::WindowId abiWindowId = {};
        VERIFY_SUCCEEDED(::ABI::Microsoft::UI::GetWindowIdFromWindow(island.parentWindow, &abiWindowId));
        mu::WindowId windowId;
        windowId.Value = abiWindowId.Value;

        island.source = ref new xaml_hosting::DesktopWindowXamlSource();
        island.source->Initialize(windowId);
        island.source->SiteBridge->MoveAndResize({ 20, 30, 300, 200 });

        island.root = ref new xaml_controls::Grid();
        island.root->Loaded += ref new xaml::RoutedEventHandler([loaded](Platform::Object^, xaml::RoutedEventArgs^)
        {
            loaded->Set();
        });
        island.source->Content = island.root;
    }

    void CloseHostedIsland(HostedIsland& island)
    {
        try
        {
            if (island.root && island.root->XamlRoot)
            {
                test_infra::TestServices::WindowHelper->SimulateInputPaneOccludedRect(island.root->XamlRoot, MakeRect(0, 0, 0, 0));
            }
            if (island.source)
            {
                island.source->Content = nullptr;
                delete island.source;   // IClosable::Close
            }
        }
        catch (...)
        {
            LOG_OUTPUT(L"Closing the test island failed.");
        }

        island.source = nullptr;
        island.root = nullptr;

        if (island.parentWindow)
        {
            ::DestroyWindow(island.parentWindow);
            island.parentWindow = nullptr;
        }
        if (island.registeredWindowClass)
        {
            ::UnregisterClassW(c_islandWindowClassName, nullptr);
            island.registeredWindowClass = false;
        }
    }

    struct OffThreadResults
    {
        HRESULT initHr = E_PENDING;
        HRESULT buttonHr = E_PENDING;
        HRESULT activateHr = E_PENDING;
        bool activatedInstance = false;
        HRESULT getWidthHr = E_PENDING;
        HRESULT setWidthHr = E_PENDING;
    };

    struct LayoutUpdatedLog
    {
        bool armed = false;
        int throwCount = 0;
        int failingHandlerQuietCalls = 0;
        int observerCalls = 0;
        int unhandledCount = 0;
        int otherUnhandledHResults = 0;
    };
}

bool XamlCoreHostingCoverageTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool XamlCoreHostingCoverageTests::TestSetup()
{
    test_infra::TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool XamlCoreHostingCoverageTests::TestCleanup()
{
    test_infra::TestServices::WindowHelper->ShutdownXaml();
    test_infra::TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void XamlCoreHostingCoverageTests::AvailableMonitorRectHonorsWorkAreaOptOutAndSimulatedInputPane()
{
    TestCleanupWrapper cleanup;

    auto island = std::make_shared<HostedIsland>();
    auto loaded = std::make_shared<Event>();

    // Clears the simulated input pane and closes the island and its window on any exit, before TestCleanupWrapper
    // resets the window content.
    auto closeIsland = wil::scope_exit([island]()
    {
        try
        {
            RunOnUIThread([island]() { CloseHostedIsland(*island); });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to close the test island.");
        }
    });

    // The test window needs content of its own for TestCleanupWrapper to reset.
    RunOnUIThread([]() { test_infra::TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid(); });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([island, loaded]() { CreateHostedIsland(*island, loaded); });
    loaded->WaitForDefault();
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([island]()
    {
        auto source = island->source;
        auto root = island->root;
        auto xamlRoot = root ? root->XamlRoot : nullptr;
        if (!source || !xamlRoot)
        {
            VERIFY_FAIL(L"The island content is not loaded.");
            return;
        }

        const float scale = static_cast<float>(xamlRoot->RasterizationScale);
        VERIFY_IS_GREATER_THAN(scale, 0.0f);

        HWND bridgeWindow = nullptr;
        VERIFY_SUCCEEDED(::ABI::Microsoft::UI::GetWindowFromWindowId(
            ::ABI::Microsoft::UI::WindowId{ source->SiteBridge->WindowId.Value },
            &bridgeWindow));
        POINT islandOrigin = {};
        VERIFY_IS_TRUE(!!::ClientToScreen(bridgeWindow, &islandOrigin));
        LOG_OUTPUT(L"Island origin (%d, %d) at rasterization scale %f.", islandOrigin.x, islandOrigin.y, scale);

        const wf::Point target(10.0f, 10.0f);
        const POINT targetPhysical = { islandOrigin.x + lround(target.X * scale), islandOrigin.y + lround(target.Y * scale) };
        MONITORINFO monitorInfo = { sizeof(monitorInfo) };
        VERIFY_IS_TRUE(!!::GetMonitorInfoW(::MonitorFromPoint(targetPhysical, MONITOR_DEFAULTTONEAREST), &monitorInfo));

        const wf::Rect workAreaClient = ToClientLogical(monitorInfo.rcWork, islandOrigin, scale);
        const wf::Rect monitorClient = ToClientLogical(monitorInfo.rcMonitor, islandOrigin, scale);
        const wf::Rect workAreaScreen = ToScreenLogical(monitorInfo.rcWork, scale);
        const wf::Rect monitorScreen = ToScreenLogical(monitorInfo.rcMonitor, scale);
        const wf::Rect noInputPane = MakeRect(0, 0, 0, 0);

        // The offset and the target point do not depend on the work area option or on the input pane.
        auto verifyPositions = [&](const MonitorBoundsQuery& query)
        {
            VERIFY_ARE_EQUAL(static_cast<float>(islandOrigin.x), query.screenOffset.X);
            VERIFY_ARE_EQUAL(static_cast<float>(islandOrigin.y), query.screenOffset.Y);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs(query.targetScreenPhysical.X - (islandOrigin.x + target.X * scale)), 1.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::fabs(query.targetScreenPhysical.Y - (islandOrigin.y + target.Y * scale)), 1.0f);
        };

        LOG_OUTPUT(L"By default popups are constrained to the work area.");
        VERIFY_IS_TRUE(source->ShouldConstrainPopupsToWorkArea);
        auto query = QueryMonitorBounds(root, target);
        verifyPositions(query);
        VerifyRectNear(workAreaClient, query.available, L"Work area in client DIPs");
        VerifyRectEquals(noInputPane, query.inputPaneOcclusion);

        LOG_OUTPUT(L"With ShouldConstrainPopupsToWorkArea=false the whole monitor is available.");
        source->ShouldConstrainPopupsToWorkArea = false;
        VERIFY_IS_FALSE(source->ShouldConstrainPopupsToWorkArea);
        if (::EqualRect(&monitorInfo.rcWork, &monitorInfo.rcMonitor))
        {
            LOG_OUTPUT(L"The work area equals the monitor on this machine, so the option cannot change the result here.");
        }
        query = QueryMonitorBounds(root, target);
        verifyPositions(query);
        VerifyRectNear(monitorClient, query.available, L"Monitor in client DIPs");
        VerifyRectEquals(noInputPane, query.inputPaneOcclusion);

        LOG_OUTPUT(L"A simulated input pane at the bottom of the monitor is reported and shortens the available height.");
        const wf::Rect bottomPane = MakeRect(monitorScreen.X, monitorScreen.Y + monitorScreen.Height - 200.0f, 400.0f, 200.0f);
        test_infra::TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, bottomPane);
        query = QueryMonitorBounds(root, target);
        verifyPositions(query);
        VerifyRectEquals(bottomPane, query.inputPaneOcclusion);
        wf::Rect expected = monitorClient;
        expected.Height -= OverlapHeight(monitorScreen, bottomPane);
        VerifyRectNear(expected, query.available, L"Monitor above the input pane");

        LOG_OUTPUT(L"Constrained to the work area, only the part of the pane inside the work area is subtracted.");
        source->ShouldConstrainPopupsToWorkArea = true;
        query = QueryMonitorBounds(root, target);
        verifyPositions(query);
        VerifyRectEquals(bottomPane, query.inputPaneOcclusion);
        expected = workAreaClient;
        expected.Height -= OverlapHeight(workAreaScreen, bottomPane);
        VerifyRectNear(expected, query.available, L"Work area above the input pane");

        LOG_OUTPUT(L"A simulated input pane outside the monitor is reported but does not shorten the area.");
        const wf::Rect outsidePane = MakeRect(monitorScreen.X + monitorScreen.Width + 1000.0f, monitorScreen.Y, 400.0f, 200.0f);
        test_infra::TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, outsidePane);
        query = QueryMonitorBounds(root, target);
        VerifyRectEquals(outsidePane, query.inputPaneOcclusion);
        VerifyRectNear(workAreaClient, query.available, L"Work area next to a pane outside the monitor");

        LOG_OUTPUT(L"A simulated input pane taller than the monitor leaves no available height, never a negative one.");
        source->ShouldConstrainPopupsToWorkArea = false;
        const wf::Rect coveringPane = MakeRect(monitorScreen.X, monitorScreen.Y, monitorScreen.Width, monitorScreen.Height + 100.0f);
        test_infra::TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, coveringPane);
        query = QueryMonitorBounds(root, target);
        VerifyRectEquals(coveringPane, query.inputPaneOcclusion);
        // The overlap is the whole monitor height, up to float rounding of the intersection.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(query.available.Height, 0.0f);
        VERIFY_IS_LESS_THAN_OR_EQUAL(query.available.Height, 0.05f);
        VerifyNear(monitorClient.X, query.available.X, L"X under a covering pane");
        VerifyNear(monitorClient.Width, query.available.Width, L"Width under a covering pane");

        LOG_OUTPUT(L"A simulated input pane with no height is not a simulation: the real (hidden) input pane is used.");
        const wf::Rect flatPane = MakeRect(monitorScreen.X, monitorScreen.Y + monitorScreen.Height - 200.0f, 400.0f, 0.0f);
        test_infra::TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, flatPane);
        query = QueryMonitorBounds(root, target);
        VerifyRectEquals(noInputPane, query.inputPaneOcclusion);
        VerifyRectNear(monitorClient, query.available, L"Monitor with a flat simulated pane");

        LOG_OUTPUT(L"Clearing the simulation restores the real input pane.");
        test_infra::TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, noInputPane);
        query = QueryMonitorBounds(root, target);
        VerifyRectEquals(noInputPane, query.inputPaneOcclusion);
        VerifyRectNear(monitorClient, query.available, L"Monitor after clearing the simulation");
    });
}

void XamlCoreHostingCoverageTests::SimulatedThemeChangeRestoresSystemFontScale()
{
    TestCleanupWrapper cleanup;

    xaml_controls::TextBlock^ text = nullptr;
    xaml_controls::Border^ themed = nullptr;

    // Font scale and theming are process-wide: leave the defaults the test infrastructure expects on every exit,
    // and release the elements on the UI thread.
    auto restore = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                test_infra::TestServices::FontHelper->UpdateFontScale(1.0f);
                text = nullptr;
                themed = nullptr;
            });
            test_infra::TestServices::ThemingHelper->RestoreDefaultState();
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to restore the font scale or the theming state.");
        }
    });

    RunOnUIThread([&]()
    {
        auto panel = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <TextBlock x:Name='ScaledText' Text='Scaled text' FontSize='20' />"
            L"  <Border x:Name='ThemedBorder' Width='40' Height='40' Background='{ThemeResource ApplicationPageBackgroundThemeBrush}' />"
            L"</StackPanel>"));
        text = safe_cast<xaml_controls::TextBlock^>(panel->FindName(L"ScaledText"));
        themed = safe_cast<xaml_controls::Border^>(panel->FindName(L"ThemedBorder"));
        test_infra::TestServices::WindowHelper->WindowContent = panel;
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    // A simulated theme change re-reads the system text scale factor. Start from that state, so the font scale before
    // the override is the system one whatever an earlier test left behind.
    test_infra::TestServices::ThemingHelper->SimulateThemeChanged();
    test_infra::TestServices::WindowHelper->WaitForIdle();

    double systemHeight = 0.0;
    double systemTextScale = 0.0;
    ::Windows::UI::Color colorBefore = {};
    RunOnUIThread([&]()
    {
        if (!text || !themed)
        {
            VERIFY_FAIL(L"The test content did not load.");
            return;
        }
        VERIFY_IS_TRUE(text->IsTextScaleFactorEnabled);
        systemHeight = text->ActualHeight;
        systemTextScale = (ref new ::Windows::UI::ViewManagement::UISettings())->TextScaleFactor;
        LOG_OUTPUT(L"Height at the system font scale: %f. System text scale factor: %f.", systemHeight, systemTextScale);

        auto brush = dynamic_cast<xaml_media::SolidColorBrush^>(themed->Background);
        VERIFY_IS_NOT_NULL(brush);
        if (brush)
        {
            colorBefore = brush->Color;
        }
    });
    VERIFY_IS_GREATER_THAN(systemHeight, 0.0);
    VERIFY_IS_GREATER_THAN(systemTextScale, 0.0);
    if (systemHeight <= 0.0 || systemTextScale <= 0.0)
    {
        return;
    }

    // The override differs from the system scale, so replacing it is observable on every machine.
    const float overrideScale = (systemTextScale >= 1.5) ? 1.0f : 2.0f;
    LOG_OUTPUT(L"Override the font scale to %f.", overrideScale);
    RunOnUIThread([overrideScale]() { test_infra::TestServices::FontHelper->UpdateFontScale(overrideScale); });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    double scaledHeight = 0.0;
    RunOnUIThread([&]() { scaledHeight = text->ActualHeight; });
    LOG_OUTPUT(L"Height at the overridden font scale: %f.", scaledHeight);
    if (overrideScale > systemTextScale)
    {
        VERIFY_IS_GREATER_THAN(scaledHeight, systemHeight);
    }
    else
    {
        VERIFY_IS_LESS_THAN(scaledHeight, systemHeight);
    }

    LOG_OUTPUT(L"Simulate a system theme change.");
    test_infra::TestServices::ThemingHelper->SimulateThemeChanged();
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        const double heightAfterThemeChange = text->ActualHeight;
        LOG_OUTPUT(L"Height after the theme change: %f.", heightAfterThemeChange);

        // The theme change notification re-reads the system text scale factor, which replaces the override.
        VERIFY_ARE_EQUAL(systemHeight, heightAfterThemeChange);
        VERIFY_IS_TRUE(text->IsTextScaleFactorEnabled);

        // The theme did not change, so the theme resource still resolves to the same color.
        auto brush = dynamic_cast<xaml_media::SolidColorBrush^>(themed->Background);
        VERIFY_IS_NOT_NULL(brush);
        if (brush)
        {
            const auto color = brush->Color;
            LOG_OUTPUT(L"Theme brush before #%02X%02X%02X%02X, after the theme change #%02X%02X%02X%02X.",
                colorBefore.A, colorBefore.R, colorBefore.G, colorBefore.B, color.A, color.R, color.G, color.B);
            VERIFY_ARE_EQUAL(colorBefore.A, color.A);
            VERIFY_ARE_EQUAL(colorBefore.R, color.R);
            VERIFY_ARE_EQUAL(colorBefore.G, color.G);
            VERIFY_ARE_EQUAL(colorBefore.B, color.B);
        }
    });
}

void XamlCoreHostingCoverageTests::FailingLayoutUpdatedHandlerDoesNotStopLayout()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    auto log = std::make_shared<LayoutUpdatedLog>();
    xaml_controls::Border^ failing = nullptr;
    xaml_controls::Border^ observer = nullptr;
    wf::EventRegistrationToken failingToken = {};
    wf::EventRegistrationToken observerToken = {};
    wf::EventRegistrationToken unhandledToken = {};

    // Declared after the handler state, so it runs first: detaches every handler and releases the elements on the
    // UI thread on any exit.
    auto detachHandlers = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                if (failing && failingToken.Value != 0)
                {
                    failing->LayoutUpdated -= failingToken;
                }
                if (observer && observerToken.Value != 0)
                {
                    observer->LayoutUpdated -= observerToken;
                }
                if (unhandledToken.Value != 0)
                {
                    xaml::Application::Current->UnhandledException -= unhandledToken;
                }
                failing = nullptr;
                observer = nullptr;
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to detach the test handlers.");
        }
    });

    RunOnUIThread([&]()
    {
        // Handled=true keeps the reported handler failure from failing the app fast.
        unhandledToken = xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
            [log](Platform::Object^, xaml::UnhandledExceptionEventArgs^ args)
            {
                ++log->unhandledCount;
                if (args->Exception.Value != E_FAIL)
                {
                    ++log->otherUnhandledHResults;
                }
                args->Handled = true;
            });

        failing = ref new xaml_controls::Border();
        failing->Width = 100;
        failing->Height = 40;
        observer = ref new xaml_controls::Border();
        observer->Width = 100;
        observer->Height = 40;
        auto panel = ref new xaml_controls::StackPanel();
        panel->Children->Append(failing);
        panel->Children->Append(observer);
        test_infra::TestServices::WindowHelper->WindowContent = panel;
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        if (!failing || !observer)
        {
            VERIFY_FAIL(L"The test content was not created.");
            return;
        }

        // Fails exactly once, on the first LayoutUpdated after it is armed.
        failingToken = failing->LayoutUpdated += ref new wf::EventHandler<Platform::Object^>(
            [log](Platform::Object^, Platform::Object^)
            {
                if (log->armed)
                {
                    log->armed = false;
                    ++log->throwCount;
                    throw ref new Platform::Exception(E_FAIL);
                }
                ++log->failingHandlerQuietCalls;
            });
        observerToken = observer->LayoutUpdated += ref new wf::EventHandler<Platform::Object^>(
            [log](Platform::Object^, Platform::Object^)
            {
                ++log->observerCalls;
            });
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"Resize the element while its LayoutUpdated handler fails.");
    RunOnUIThread([&]()
    {
        if (!failing || failingToken.Value == 0)
        {
            VERIFY_FAIL(L"The failing handler is not attached.");
            return;
        }
        log->armed = true;
        failing->Width = 120;
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    int observerCallsBefore = 0;
    int quietCallsBefore = 0;
    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Handler failures %d, unhandled error reports %d (other HRESULTs %d), observer calls %d.",
            log->throwCount, log->unhandledCount, log->otherUnhandledHResults, log->observerCalls);
        VERIFY_ARE_EQUAL(1, log->throwCount);
        VERIFY_IS_FALSE(log->armed);

        // DXamlCore::RaiseEvent passes the failure to ErrorHelper::ReportUnhandledError, but whether that reaches
        // Application.UnhandledException in the TAEF host depends on the host's CoreApplication error routing
        // (RoReportUnhandledError and FinalUnhandledErrorDetected), which has been seen to deliver or not deliver
        // such reports for the same build depending on which tests ran before in the process. So the count is only
        // bounded here, and a delivered report must carry the handler's HRESULT. The handler is registered so that a
        // delivered report can't fail the host fast.
        VERIFY_IS_LESS_THAN_OR_EQUAL(log->unhandledCount, log->throwCount);
        VERIFY_ARE_EQUAL(0, log->otherUnhandledHResults);

        // The layout pass that raised the failing event was applied.
        VERIFY_ARE_EQUAL(120.0, failing->ActualWidth);

        failing->LayoutUpdated -= failingToken;
        failingToken.Value = 0;
        observerCallsBefore = log->observerCalls;
        quietCallsBefore = log->failingHandlerQuietCalls;

        LOG_OUTPUT(L"Resize again without the failing handler.");
        failing->Width = 160;
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Observer calls %d (before the second resize %d), unhandled error reports %d.",
            log->observerCalls, observerCallsBefore, log->unhandledCount);
        VERIFY_IS_GREATER_THAN(log->observerCalls, observerCallsBefore);
        VERIFY_ARE_EQUAL(quietCallsBefore, log->failingHandlerQuietCalls);
        VERIFY_ARE_EQUAL(1, log->throwCount);
        VERIFY_IS_LESS_THAN_OR_EQUAL(log->unhandledCount, 1);
        VERIFY_ARE_EQUAL(0, log->otherUnhandledHResults);
        VERIFY_ARE_EQUAL(160.0, failing->ActualWidth);
    });
}

void XamlCoreHostingCoverageTests::FailingLayoutUpdatedHandlerReportsUnhandledError()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    auto log = std::make_shared<LayoutUpdatedLog>();
    xaml_controls::Border^ failing = nullptr;
    wf::EventRegistrationToken failingToken = {};
    wf::EventRegistrationToken unhandledToken = {};

    // Declared after the handler state, so it runs first: detaches every handler and releases the element on the UI
    // thread on any exit.
    auto detachHandlers = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                if (failing && failingToken.Value != 0)
                {
                    failing->LayoutUpdated -= failingToken;
                }
                if (unhandledToken.Value != 0)
                {
                    xaml::Application::Current->UnhandledException -= unhandledToken;
                }
                failing = nullptr;
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to detach the test handlers.");
        }
    });

    RunOnUIThread([&]()
    {
        // Handled=true keeps the reported handler failure from failing the app fast.
        unhandledToken = xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
            [log](Platform::Object^, xaml::UnhandledExceptionEventArgs^ args)
            {
                ++log->unhandledCount;
                if (args->Exception.Value != E_FAIL)
                {
                    ++log->otherUnhandledHResults;
                }
                args->Handled = true;
            });

        failing = ref new xaml_controls::Border();
        failing->Width = 100;
        failing->Height = 40;
        auto panel = ref new xaml_controls::StackPanel();
        panel->Children->Append(failing);
        test_infra::TestServices::WindowHelper->WindowContent = panel;

        // Fails exactly once, on the first LayoutUpdated after it is armed.
        failingToken = failing->LayoutUpdated += ref new wf::EventHandler<Platform::Object^>(
            [log](Platform::Object^, Platform::Object^)
            {
                if (log->armed)
                {
                    log->armed = false;
                    ++log->throwCount;
                    throw ref new Platform::Exception(E_FAIL);
                }
            });
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(0, log->unhandledCount, L"Nothing is reported before the handler fails");
        log->armed = true;
        failing->Width = 120;
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Handler failures %d, unhandled error reports %d (other HRESULTs %d).",
            log->throwCount, log->unhandledCount, log->otherUnhandledHResults);
        VERIFY_ARE_EQUAL(1, log->throwCount);
        // The failure of an app event handler is reported once through Application.UnhandledException, with the
        // handler's HRESULT, and the layout pass that raised the event is still applied.
        VERIFY_ARE_EQUAL(1, log->unhandledCount);
        VERIFY_ARE_EQUAL(0, log->otherUnhandledHResults);
        VERIFY_ARE_EQUAL(120.0, failing->ActualWidth);
    });
}

void XamlCoreHostingCoverageTests::OffThreadActivationAndPropertyAccessReportWrongThread()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrors;

    xaml_shapes::Rectangle^ rectangle = nullptr;
    // The worker thread gets only this non-owning ABI pointer, so it never adds or releases a reference to a Xaml
    // object. The reference held here is released on the UI thread (or deliberately kept if the worker is still running).
    Microsoft::WRL::ComPtr<::ABI::Microsoft::UI::Xaml::IFrameworkElement> rectangleAbi;

    // The threading assert override is process-wide in this core: turn the assert back on (its default) and release
    // the element on the UI thread on every exit path, without throwing. (ThreadingAssertOverride.h is not used here:
    // its destructor calls RunOnUIThread without catching.)
    auto restore = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                test_infra::TestServices::WindowHelper->SetThreadingAssertOverride(true);
                rectangleAbi.Reset();
                rectangle = nullptr;
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Failed to restore the threading assert.");
        }
    });

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"On the UI thread, the same activations succeed.");
        auto button = ref new xaml_controls::Button();
        VERIFY_IS_NOT_NULL(button);
        wrl::ComPtr<IInspectable> instance;
        VERIFY_SUCCEEDED(::RoActivateInstance(wrl::Wrappers::HStringReference(c_rectangleClassName).Get(), &instance));
        VERIFY_IS_NOT_NULL(instance.Get());

        rectangle = ref new xaml_shapes::Rectangle();
        rectangle->Width = 10;
        rectangle->Height = 10;
        auto panel = ref new xaml_controls::StackPanel();
        panel->Children->Append(rectangle);
        test_infra::TestServices::WindowHelper->WindowContent = panel;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(rectangle)->QueryInterface(IID_PPV_ARGS(&rectangleAbi)));

        // Wrong-thread access asserts in checked builds unless the assert is overridden.
        test_infra::TestServices::WindowHelper->SetThreadingAssertOverride(false);
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();
    VERIFY_IS_NOT_NULL(rectangle);
    VERIFY_IS_NOT_NULL(rectangleAbi.Get());
    if (!rectangle || !rectangleAbi)
    {
        return;
    }

    auto results = std::make_shared<OffThreadResults>();
    auto done = std::make_shared<Event>();
    ::ABI::Microsoft::UI::Xaml::IFrameworkElement* rectangleNoRef = rectangleAbi.Get();

    // With EnableCoreShutdown on, an activation factory lets a thread without a Xaml core through only when that
    // thread's core is idle, so the off-thread activations also exercise the "no core is not idle" decision. The
    // override is restored as soon as the worker is done, before any further Xaml work.
    std::optional<RuntimeEnabledFeatureOverride> coreShutdownOverride;
    coreShutdownOverride.emplace(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableCoreShutdown, true);

    std::thread worker([results, done, rectangleNoRef]()
    {
        try
        {
            results->initHr = ::RoInitialize(RO_INIT_SINGLETHREADED);
            if (SUCCEEDED(results->initHr))
            {
                results->buttonHr = CallAndGetHResult([]()
                {
                    auto button = ref new xaml_controls::Button();
                    // Not expected. Keep it alive rather than releasing a Xaml object off its thread.
                    reinterpret_cast<IUnknown*>(button)->AddRef();
                });

                wrl::ComPtr<IInspectable> instance;
                results->activateHr = ::RoActivateInstance(wrl::Wrappers::HStringReference(c_rectangleClassName).Get(), &instance);
                results->activatedInstance = instance != nullptr;
                // Not expected. Keep it alive rather than releasing a Xaml object off its thread.
                std::ignore = instance.Detach();

                DOUBLE width = 0;
                results->getWidthHr = rectangleNoRef->get_Width(&width);
                results->setWidthHr = rectangleNoRef->put_Width(5);

                ::RoUninitialize();
            }
        }
        catch (...)
        {
        }

        try
        {
            done->Set();
        }
        catch (...)
        {
        }
    });

    const bool finished = done->WaitForNoThrow();
    if (finished)
    {
        worker.join();
    }
    else
    {
        // Results and the event are shared with the worker, so it can finish on its own. It may still use the element,
        // so keep the element alive by deliberately leaking this reference.
        std::ignore = rectangleAbi.Detach();
        worker.detach();
    }
    coreShutdownOverride.reset();
    VERIFY_IS_TRUE(finished);
    if (!finished)
    {
        return;
    }

    LOG_OUTPUT(L"Off-thread: RoInitialize 0x%08X, Button 0x%08X, RoActivateInstance 0x%08X, get Width 0x%08X, set Width 0x%08X.",
        static_cast<unsigned int>(results->initHr),
        static_cast<unsigned int>(results->buttonHr),
        static_cast<unsigned int>(results->activateHr),
        static_cast<unsigned int>(results->getWidthHr),
        static_cast<unsigned int>(results->setWidthHr));
    VERIFY_ARE_EQUAL(S_OK, results->initHr);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, results->buttonHr);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, results->activateHr);
    VERIFY_IS_FALSE(results->activatedInstance);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, results->getWidthHr);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, results->setWidthHr);

    RunOnUIThread([&]() { VERIFY_ARE_EQUAL(10.0, rectangle->Width); });
    test_infra::TestServices::WindowHelper->WaitForIdle();
    RunOnUIThread([&]() { VERIFY_ARE_EQUAL(10.0, rectangle->ActualWidth); });
}

void XamlCoreHostingCoverageTests::AutomationPeerRawProviderQueryBeforeUiaClient()
{
    TestCleanupWrapper cleanup;

    xaml_controls::Button^ button = nullptr;
    auto releaseButton = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]() { button = nullptr; });
        }
        catch (...)
        {
        }
    });

    RunOnUIThread([&]()
    {
        button = ref new xaml_controls::Button();
        button->Content = ref new Platform::String(L"Button");
        xaml_automation::AutomationProperties::SetName(button, ref new Platform::String(c_peerName));
        auto panel = ref new xaml_controls::StackPanel();
        panel->Children->Append(button);
        test_infra::TestServices::WindowHelper->WindowContent = panel;
    });
    test_infra::TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        // Precondition: no UIA client has asked the Xaml core's window for its provider (WM_GETOBJECT), so the core
        // has no UIA host window. The test host's content is in a DesktopWindowXamlSource island and this test makes
        // no UIA client call, so DXamlCore::CreateProviderForAP has no host window to create a UIA wrapper for the
        // peer, and the peer refuses the provider interface.
        auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
        VERIFY_IS_NOT_NULL(peer);
        if (!peer)
        {
            return;
        }
        auto peerName = peer->GetName();
        VERIFY_IS_TRUE(peerName != nullptr && wcscmp(c_peerName, peerName->Data()) == 0);

        auto peerInspectable = reinterpret_cast<IInspectable*>(peer);
        wrl::ComPtr<IRawElementProviderFragment> first;
        wrl::ComPtr<IRawElementProviderFragment> second;
        const HRESULT firstHr = peerInspectable->QueryInterface(IID_PPV_ARGS(&first));
        const HRESULT secondHr = peerInspectable->QueryInterface(IID_PPV_ARGS(&second));
        LOG_OUTPUT(L"IRawElementProviderFragment query: first 0x%08X (%s), second 0x%08X (%s).",
            static_cast<unsigned int>(firstHr), first ? L"provider" : L"null",
            static_cast<unsigned int>(secondHr), second ? L"provider" : L"null");

        VERIFY_ARE_EQUAL(E_NOINTERFACE, firstHr);
        VERIFY_IS_NULL(first.Get());
        VERIFY_ARE_EQUAL(E_NOINTERFACE, secondHr, L"A repeated query should give the same result.");
        VERIFY_IS_NULL(second.Get());

        // The refused queries leave the peer usable and still the element's peer.
        VERIFY_IS_TRUE(IdentityOf(peer) == IdentityOf(xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(button)));
        auto nameAfter = peer->GetName();
        VERIFY_IS_TRUE(nameAfter != nullptr && wcscmp(c_peerName, nameAfter->Data()) == 0);
    });
}

} } } } } }
