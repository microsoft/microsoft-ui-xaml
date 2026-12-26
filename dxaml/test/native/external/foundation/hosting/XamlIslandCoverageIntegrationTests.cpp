// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlIslandCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <HostingCoverageTestHelpers.h>
#include <windows.ui.composition.h>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

#pragma warning(disable:4698) // XamlIsland.ShouldConstrainPopupsToWorkArea is an experimental member.

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    namespace
    {
        // One hwnd-less island hosted under a Border of the test window.
        struct HostedIsland
        {
            xaml::XamlIsland^ island;
            Microsoft::UI::Content::ChildSiteLink^ link;
            xaml_controls::Button^ button;
        };

        HostedIsland ConnectIsland(xaml::XamlIsland^ island, xaml_controls::Border^ host)
        {
            auto visual = safe_cast<Microsoft::UI::Composition::ContainerVisual^>(xaml_hosting::ElementCompositionPreview::GetElementVisual(host));
            auto link = Microsoft::UI::Content::ChildSiteLink::Create(host->XamlRoot->ContentIsland, visual);
            link->Connect(island->ContentIsland);
            link->ActualSize = host->ActualSize;
            auto button = ref new xaml_controls::Button();
            button->Content = L"1";
            auto grid = ref new xaml_controls::Grid();
            grid->Children->Append(button);
            island->Content = grid;
            return { island, link, button };
        }

        void CloseIslandNoThrow(HostedIsland& hosted)
        {
            try
            {
                if (hosted.island)
                {
                    hosted.island->Content = nullptr;
                    delete hosted.island; // IClosable.Close
                }
                if (hosted.link)
                {
                    delete hosted.link;
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing an island failed.");
            }
            hosted = {};
        }

        struct MonitorRects
        {
            wf::Rect available;
            float expectedWorkWidth;
            float expectedWorkHeight;
            float expectedMonitorWidth;
            float expectedMonitorHeight;
            bool monitorInfoRead;
        };

        // Reads the popup-available monitor rect the product computes for the element's visual tree, and the work-area
        // and full-monitor sizes (in DIPs) of the monitor that rect was computed for.
        MonitorRects ReadMonitorRects(xaml::UIElement^ element)
        {
            MonitorRects result = {};
            RunOnUIThread([&]()
            {
                wf::Point screenOffset = {};
                wf::Point targetPhysical = {};
                wf::Rect inputPane = {};
                TestServices::WindowHelper->GetAvailableMonitorBounds(element, wf::Point{ 1, 1 }, &result.available, &screenOffset, &targetPhysical, &inputPane);
                const float scale = static_cast<float>(element->XamlRoot->RasterizationScale);
                POINT point = { static_cast<LONG>(targetPhysical.X), static_cast<LONG>(targetPhysical.Y) };
                MONITORINFO info = { sizeof(MONITORINFO) };
                if (::GetMonitorInfoW(::MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST), &info) && scale > 0)
                {
                    result.monitorInfoRead = true;
                    result.expectedWorkWidth = (info.rcWork.right - info.rcWork.left) / scale;
                    result.expectedWorkHeight = (info.rcWork.bottom - info.rcWork.top) / scale;
                    result.expectedMonitorWidth = (info.rcMonitor.right - info.rcMonitor.left) / scale;
                    result.expectedMonitorHeight = (info.rcMonitor.bottom - info.rcMonitor.top) / scale;
                }
            });
            LOG_OUTPUT(L"available=(%.2f,%.2f,%.2f,%.2f) work=%.2fx%.2f monitor=%.2fx%.2f", result.available.X, result.available.Y,
                result.available.Width, result.available.Height, result.expectedWorkWidth, result.expectedWorkHeight,
                result.expectedMonitorWidth, result.expectedMonitorHeight);
            return result;
        }

        void VerifySize(const MonitorRects& rects, bool constrained)
        {
            const float width = constrained ? rects.expectedWorkWidth : rects.expectedMonitorWidth;
            const float height = constrained ? rects.expectedWorkHeight : rects.expectedMonitorHeight;
            VERIFY_IS_TRUE(width > 0 && height > 0);
            VERIFY_IS_LESS_THAN(std::fabs(rects.available.Width - width), 0.01f);
            VERIFY_IS_LESS_THAN(std::fabs(rects.available.Height - height), 0.01f);
        }

        // A closed island turns every brush away, so this one needs no Compositor.
        class CompositionBrushDouble : public Microsoft::WRL::RuntimeClass<ABI::Windows::UI::Composition::ICompositionBrush>
        {
            InspectableClass(L"Microsoft.UI.Xaml.Tests.Foundation.Hosting.CompositionBrushDouble", BaseTrust);
        };
    }

    bool XamlIslandCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlIslandCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlIslandCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlIslandCoverageIntegrationTests::VerifyShouldConstrainPopupsToWorkAreaPerIsland()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Border^ hostA = nullptr;
        xaml_controls::Border^ hostB = nullptr;
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            hostA = ref new xaml_controls::Border();
            hostA->Width = 220;
            hostA->Height = 90;
            hostB = ref new xaml_controls::Border();
            hostB->Width = 220;
            hostB->Height = 90;
            root->Children->Append(hostA);
            root->Children->Append(hostB);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        HostedIsland a = {};
        HostedIsland b = {};
        auto closeIslands = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { CloseIslandNoThrow(a); CloseIslandNoThrow(b); });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the islands failed.");
            }
        });

        HRESULT activateHr = E_FAIL;
        bool activatedIsClosable = false, activatedHasContentIsland = false;
        bool defaultA = false, defaultB = false;
        RunOnUIThread([&]()
        {
            a = ConnectIsland(ref new xaml::XamlIsland(), hostA);

            // Island B comes from the plain WinRT activation path.
            Microsoft::WRL::ComPtr<IInspectable> inspectable;
            activateHr = ::RoActivateInstance(Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.XamlIsland").Get(), &inspectable);
            if (SUCCEEDED(activateHr))
            {
                auto object = reinterpret_cast<Platform::Object^>(inspectable.Get());
                activatedIsClosable = dynamic_cast<Platform::IDisposable^>(object) != nullptr;
                auto islandB = safe_cast<xaml::XamlIsland^>(object);
                activatedHasContentIsland = islandB->ContentIsland != nullptr;
                b = ConnectIsland(islandB, hostB);
            }
            defaultA = a.island->ShouldConstrainPopupsToWorkArea;
            defaultB = b.island ? b.island->ShouldConstrainPopupsToWorkArea : false;
        });
        VERIFY_SUCCEEDED(activateHr);
        VERIFY_IS_TRUE(activatedIsClosable);
        VERIFY_IS_TRUE(activatedHasContentIsland);
        VERIFY_IS_NOT_NULL(b.island);
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(defaultA);
        VERIFY_IS_TRUE(defaultB);

        LOG_OUTPUT(L"A=false: only island A stops constraining popups to the work area.");
        bool readA = true, readB = false;
        RunOnUIThread([&]()
        {
            a.island->ShouldConstrainPopupsToWorkArea = false;
            readA = a.island->ShouldConstrainPopupsToWorkArea;
            readB = b.island->ShouldConstrainPopupsToWorkArea;
        });
        VERIFY_IS_FALSE(readA);
        VERIFY_IS_TRUE(readB);
        auto rectsA1 = ReadMonitorRects(a.button);
        VERIFY_IS_TRUE(rectsA1.monitorInfoRead);
        // The two modes are only distinguishable when the work area is smaller than the monitor (e.g. a taskbar is present).
        if (rectsA1.expectedWorkHeight == rectsA1.expectedMonitorHeight && rectsA1.expectedWorkWidth == rectsA1.expectedMonitorWidth)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"This test needs a monitor whose work area is smaller than the monitor (taskbar present); here they are equal.");
            return;
        }
        auto rectsB1 = ReadMonitorRects(b.button);
        VerifySize(rectsA1, false);
        VerifySize(rectsB1, true);

        LOG_OUTPUT(L"A=true, B=false: the islands swap.");
        RunOnUIThread([&]()
        {
            a.island->ShouldConstrainPopupsToWorkArea = true;
            b.island->ShouldConstrainPopupsToWorkArea = false;
            readA = a.island->ShouldConstrainPopupsToWorkArea;
            readB = b.island->ShouldConstrainPopupsToWorkArea;
        });
        VERIFY_IS_TRUE(readA);
        VERIFY_IS_FALSE(readB);
        auto rectsA2 = ReadMonitorRects(a.button);
        auto rectsB2 = ReadMonitorRects(b.button);
        VerifySize(rectsA2, true);
        VerifySize(rectsB2, false);

        VERIFY_IS_TRUE(rectsA1.available.Width != rectsA2.available.Width || rectsA1.available.Height != rectsA2.available.Height);
    }

    void XamlIslandCoverageIntegrationTests::VerifyMembersOfClosedIsland()
    {
        TestCleanupWrapper cleanup;
        RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid(); });
        TestServices::WindowHelper->WaitForIdle();

        DisableErrorReportingScopeGuard expectedErrors;
        RunOnUIThread([]()
        {
            auto island = ref new xaml::XamlIsland();
            island->Content = ref new xaml_controls::Grid();
            delete island; // IClosable.Close

            // Each member is logged before it is used, so the log names the one that ends the process.
            LOG_OUTPUT(L"Closed island: Content");
            VERIFY_IS_NULL(island->Content);
            VERIFY_ARE_EQUAL(S_OK, CallAndGetHResult([&]() { island->Content = nullptr; }));
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CallAndGetHResult([&]() { island->Content = ref new xaml_controls::Grid(); }));

            LOG_OUTPUT(L"Closed island: ContentIsland");
            VERIFY_IS_NULL(island->ContentIsland);

            LOG_OUTPUT(L"Closed island: SystemBackdrop");
            VERIFY_IS_NULL(island->SystemBackdrop);
            VERIFY_ARE_EQUAL(S_OK, CallAndGetHResult([&]() { island->SystemBackdrop = nullptr; }));
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CallAndGetHResult([&]() { island->SystemBackdrop = ref new xaml_media::DesktopAcrylicBackdrop(); }));

            LOG_OUTPUT(L"Closed island: ICompositionSupportsSystemBackdrop.SystemBackdrop");
            auto target = safe_cast<Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^>(island);
            Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ICompositionBrush> brush = Microsoft::WRL::Make<CompositionBrushDouble>();
            VERIFY_IS_NULL(target->SystemBackdrop);
            VERIFY_ARE_EQUAL(S_OK, CallAndGetHResult([&]() { target->SystemBackdrop = nullptr; }));
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CallAndGetHResult([&]() { target->SystemBackdrop = reinterpret_cast<::Windows::UI::Composition::CompositionBrush^>(brush.Get()); }));

            LOG_OUTPUT(L"Closed island: ShouldConstrainPopupsToWorkArea");
            VERIFY_IS_TRUE(island->ShouldConstrainPopupsToWorkArea);
            VERIFY_ARE_EQUAL(S_OK, CallAndGetHResult([&]() { island->ShouldConstrainPopupsToWorkArea = false; }));
            VERIFY_IS_TRUE(island->ShouldConstrainPopupsToWorkArea);

            LOG_OUTPUT(L"Closed island: Close");
            VERIFY_ARE_EQUAL(S_OK, CallAndGetHResult([&]() { delete island; }));
        });
    }

} } } } } }
