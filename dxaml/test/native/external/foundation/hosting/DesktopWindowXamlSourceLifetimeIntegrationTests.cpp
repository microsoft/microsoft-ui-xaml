// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DesktopWindowXamlSourceLifetimeIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <Microsoft.UI.Xaml.h>
#include <Microsoft.UI.Interop.h>
#include <windows.ui.composition.h>
#include <algorithm>
#include <string>
#include <thread>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    // Records the SystemBackdrop target callbacks (UI thread only).
    ref class DwxsLifetimeTrackingBackdrop : public xaml_media::SystemBackdrop
    {
    internal:
        DwxsLifetimeTrackingBackdrop() : ConnectedCount(0), DisconnectedCount(0) {}

        int ConnectedCount;
        int DisconnectedCount;
        Platform::Object^ ConnectedTarget;
        Platform::Object^ DisconnectedTarget;
        xaml::XamlRoot^ ConnectedXamlRoot;

    public:
        void OnTargetConnected(Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^ target, xaml::XamlRoot^ xamlRoot) override
        {
            ++ConnectedCount;
            ConnectedTarget = target;
            ConnectedXamlRoot = xamlRoot;
        }

        void OnTargetDisconnected(Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^ target) override
        {
            ++DisconnectedCount;
            DisconnectedTarget = target;
        }
    };

    namespace
    {
        const HRESULT c_eUnexpected = static_cast<HRESULT>(0x8000FFFF);

        // A closed source turns every brush away, so this one needs no Compositor.
        class CompositionBrushDouble : public Microsoft::WRL::RuntimeClass<ABI::Windows::UI::Composition::ICompositionBrush>
        {
            InspectableClass(L"Microsoft.UI.Xaml.Tests.Foundation.Hosting.CompositionBrushDouble", BaseTrust);
        };

        LRESULT CALLBACK DwxsLifetimeWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            return ::DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        const wchar_t c_hostWindowClassName[] = L"DwxsLifetimeIntegrationTests_Host";

        HWND CreateHostWindow(DWORD exStyle, DWORD style, int x, int y, int width, int height)
        {
            WNDCLASSEXW wc = {};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = DwxsLifetimeWndProc;
            wc.hInstance = ::GetModuleHandleW(nullptr);
            wc.lpszClassName = c_hostWindowClassName;
            ::RegisterClassExW(&wc); // Fails harmlessly with ERROR_CLASS_ALREADY_EXISTS on later calls.
            return ::CreateWindowExW(exStyle, c_hostWindowClassName, L"DwxsLifetimeIntegrationTests", style, x, y, width, height,
                nullptr, nullptr, ::GetModuleHandleW(nullptr), nullptr);
        }

        // The class's WndProc lives in this test DLL, so the class must not outlive the test that registered it.
        void UnregisterHostWindowClassNoThrow()
        {
            if (!::UnregisterClassW(c_hostWindowClassName, ::GetModuleHandleW(nullptr)))
            {
                const DWORD error = ::GetLastError();
                if (error != ERROR_CLASS_DOES_NOT_EXIST)
                {
                    LOG_OUTPUT(L"Cleanup: UnregisterClassW failed with %u.", error);
                }
            }
        }

        mu::WindowId WindowIdOf(HWND hwnd)
        {
            ABI::Microsoft::UI::WindowId id = {};
            VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowIdFromWindow(hwnd, &id));
            return mu::WindowId{ id.Value };
        }

        HWND HwndOf(mu::WindowId id)
        {
            HWND hwnd = nullptr;
            VERIFY_SUCCEEDED(ABI::Microsoft::UI::GetWindowFromWindowId(ABI::Microsoft::UI::WindowId{ id.Value }, &hwnd));
            return hwnd;
        }

        // The default cleanup waits for idle, which needs main-window content.
        void LoadMainWindowContent()
        {
            RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid(); });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Closes the sources and destroys the windows on the UI thread; never throws.
        void CloseOnUIThreadNoThrow(std::vector<xaml_hosting::DesktopWindowXamlSource^>& sources, std::vector<HWND>& windows)
        {
            try
            {
                RunOnUIThread([&]()
                {
                    for (auto& source : sources)
                    {
                        if (source)
                        {
                            try { delete source; } catch (...) { LOG_OUTPUT(L"Cleanup: closing a DesktopWindowXamlSource failed."); }
                            source = nullptr;
                        }
                    }
                    for (HWND hwnd : windows)
                    {
                        if (hwnd)
                        {
                            ::DestroyWindow(hwnd);
                        }
                    }
                    windows.clear();
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the test sources failed.");
            }
        }

        template <typename TFunction>
        HRESULT CaptureHResult(const TFunction& function)
        {
            try
            {
                function();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
        }
    }

    bool DesktopWindowXamlSourceLifetimeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DesktopWindowXamlSourceLifetimeIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DesktopWindowXamlSourceLifetimeIntegrationTests::TestCleanup()
    {
        UnregisterHostWindowClassNoThrow();
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DesktopWindowXamlSourceLifetimeIntegrationTests::VerifyInitializeParentWindowRules()
    {
        TestCleanupWrapper cleanup;
        LoadMainWindowContent();

        // A parent window owned by another thread; it is destroyed on that thread.
        struct ForeignWindow
        {
            HWND hwnd = nullptr;
            Event created;
            Event release;
        };
        auto foreign = std::make_shared<ForeignWindow>();
        std::thread worker([foreign]()
        {
            foreign->hwnd = CreateHostWindow(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, WS_POPUP, 0, 0, 120, 80);
            foreign->created.Set();
            foreign->release.WaitForNoThrow(std::chrono::milliseconds(120000));
            if (foreign->hwnd)
            {
                ::DestroyWindow(foreign->hwnd);
            }
        });
        auto joinWorker = wil::scope_exit([&worker, foreign]()
        {
            foreign->release.Set();
            if (worker.joinable())
            {
                worker.join();
            }
        });
        foreign->created.WaitForDefault();
        VERIFY_IS_NOT_NULL(foreign->hwnd);

        std::vector<xaml_hosting::DesktopWindowXamlSource^> sources(1);
        std::vector<HWND> windows;
        auto closeAll = wil::scope_exit([&]() { CloseOnUIThreadNoThrow(sources, windows); });

        HRESULT crossThreadHr = S_OK, closedHr = S_OK;
        bool bridgeAfterReject = true, bridgeAfterClose = true;
        HWND rtlHwnd = nullptr, bridgeHwnd = nullptr, bridgeParent = nullptr;
        LONG mirroredExStyle = 0;
        xaml::FlowDirection flowForced = xaml::FlowDirection::RightToLeft;
        xaml::FlowDirection flowMirrored = xaml::FlowDirection::LeftToRight;
        xaml::FlowDirection flowExplicit = xaml::FlowDirection::RightToLeft;
        bool hasOverride = false;
        Microsoft::UI::Content::ContentLayoutDirection overrideValue = Microsoft::UI::Content::ContentLayoutDirection::RightToLeft;
        std::wstring overrideClassName;

        DisableErrorReportingScopeGuard expectedErrors;
        RunOnUIThread([&]()
        {
            auto source = ref new xaml_hosting::DesktopWindowXamlSource();
            sources[0] = source;
            crossThreadHr = CaptureHResult([&]() { source->Initialize(WindowIdOf(foreign->hwnd)); });
            bridgeAfterReject = source->SiteBridge != nullptr;

            // The same instance then attaches to a mirrored parent owned by the UI thread.
            rtlHwnd = CreateHostWindow(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYOUTRTL, WS_POPUP, 40, 40, 300, 200);
            windows.push_back(rtlHwnd);
            ::ShowWindow(rtlHwnd, SW_SHOWNOACTIVATE);
            source->Initialize(WindowIdOf(rtlHwnd));

            auto bridge = source->SiteBridge;
            if (!bridge)
            {
                return;
            }
            bridgeHwnd = HwndOf(bridge->WindowId);
            bridgeParent = ::GetAncestor(bridgeHwnd, GA_PARENT);

            auto layoutOverride = bridge->LayoutDirectionOverride;
            hasOverride = layoutOverride != nullptr;
            if (hasOverride)
            {
                overrideValue = layoutOverride->Value;
                Microsoft::WRL::Wrappers::HString name;
                if (SUCCEEDED(reinterpret_cast<IInspectable*>(layoutOverride)->GetRuntimeClassName(name.GetAddressOf())))
                {
                    overrideClassName = name.GetRawBuffer(nullptr);
                }
            }

            auto gridForced = ref new xaml_controls::Grid();
            source->Content = gridForced;
            flowForced = gridForced->FlowDirection;

            // The app mirrors the bridge itself: new default-FlowDirection content follows it, explicit values stay.
            bridge->LayoutDirectionOverride = ref new Platform::Box<Microsoft::UI::Content::ContentLayoutDirection>(Microsoft::UI::Content::ContentLayoutDirection::RightToLeft);
            mirroredExStyle = ::GetWindowLongW(bridgeHwnd, GWL_EXSTYLE);
            auto gridMirrored = ref new xaml_controls::Grid();
            source->Content = gridMirrored;
            flowMirrored = gridMirrored->FlowDirection;
            auto gridExplicit = ref new xaml_controls::Grid();
            gridExplicit->FlowDirection = xaml::FlowDirection::LeftToRight;
            source->Content = gridExplicit;
            flowExplicit = gridExplicit->FlowDirection;
            bridge->LayoutDirectionOverride = ref new Platform::Box<Microsoft::UI::Content::ContentLayoutDirection>(Microsoft::UI::Content::ContentLayoutDirection::LeftToRight);

            delete source; // IClosable.Close
            closedHr = CaptureHResult([&]() { source->Initialize(WindowIdOf(rtlHwnd)); });
            bridgeAfterClose = source->SiteBridge != nullptr;
        });

        LOG_OUTPUT(L"crossThreadHr=0x%08x closedHr=0x%08x mirroredExStyle=0x%08x", static_cast<unsigned>(crossThreadHr), static_cast<unsigned>(closedHr), static_cast<unsigned>(mirroredExStyle));
        VERIFY_ARE_EQUAL(c_eUnexpected, crossThreadHr);
        VERIFY_IS_FALSE(bridgeAfterReject);

        VERIFY_IS_NOT_NULL(bridgeHwnd);
        VERIFY_ARE_EQUAL(rtlHwnd, bridgeParent);
        // XAML lays out left-to-right and forces that on its bridge, so a mirrored parent alone does not mirror content.
        VERIFY_IS_TRUE(hasOverride);
        VERIFY_ARE_EQUAL(Microsoft::UI::Content::ContentLayoutDirection::LeftToRight, overrideValue);
        // Diagnostic only: the box type is not part of the contract.
        LOG_OUTPUT(L"LayoutDirectionOverride runtime class: %s", overrideClassName.c_str());
        VERIFY_ARE_EQUAL(xaml::FlowDirection::LeftToRight, flowForced);
        VERIFY_ARE_EQUAL(xaml::FlowDirection::LeftToRight, flowExplicit);
        // The app-mirrored bridge window is RTL, so new default-FlowDirection content is mirrored to match it.
        VERIFY_IS_TRUE((mirroredExStyle & WS_EX_LAYOUTRTL) != 0);
        VERIFY_ARE_EQUAL(xaml::FlowDirection::RightToLeft, flowMirrored);

        VERIFY_ARE_EQUAL(c_eUnexpected, closedHr);
        VERIFY_IS_FALSE(bridgeAfterClose);
    }

    void DesktopWindowXamlSourceLifetimeIntegrationTests::VerifyActivatedSourceInterfaceSurfaceAndSystemBackdrop()
    {
        TestCleanupWrapper cleanup;
        LoadMainWindowContent();

        std::vector<xaml_hosting::DesktopWindowXamlSource^> sources(1);
        std::vector<HWND> windows;
        auto closeAll = wil::scope_exit([&]() { CloseOnUIThreadNoThrow(sources, windows); });

        HRESULT activateHr = E_FAIL;
        bool contentNull = false, brushNull = false, defaultBackdropNull = false;
        std::vector<GUID> iids;
        int failedQIs = 0;
        bool sameBackdrop = false, backdropNullAfterClear = false;
        bool targetsMatch = false, rootMatches = false;
        int connectedAfterSet = -1, connectedAfterSecondSet = -1, disconnectedBeforeClear = -1, disconnectedAfterClear = -1;

        RunOnUIThread([&]()
        {
            Microsoft::WRL::ComPtr<IInspectable> inspectable;
            activateHr = ::RoActivateInstance(Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Hosting.DesktopWindowXamlSource").Get(), &inspectable);
            if (FAILED(activateHr))
            {
                return;
            }

            ULONG count = 0;
            IID* reported = nullptr;
            if (SUCCEEDED(inspectable->GetIids(&count, &reported)))
            {
                for (ULONG i = 0; i < count; ++i)
                {
                    iids.push_back(reported[i]);
                    Microsoft::WRL::ComPtr<IUnknown> unk;
                    if (FAILED(inspectable->QueryInterface(reported[i], reinterpret_cast<void**>(unk.GetAddressOf()))))
                    {
                        ++failedQIs;
                    }
                }
                ::CoTaskMemFree(reported);
            }

            auto source = safe_cast<xaml_hosting::DesktopWindowXamlSource^>(reinterpret_cast<Platform::Object^>(inspectable.Get()));
            sources[0] = source;
            contentNull = source->Content == nullptr;
            brushNull = safe_cast<Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^>(source)->SystemBackdrop == nullptr;

            HWND hwnd = CreateHostWindow(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, WS_POPUP, 40, 40, 260, 180);
            windows.push_back(hwnd);
            ::ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            source->Initialize(WindowIdOf(hwnd));
            auto grid = ref new xaml_controls::Grid();
            source->Content = grid;

            defaultBackdropNull = source->SystemBackdrop == nullptr;
            auto backdrop = ref new DwxsLifetimeTrackingBackdrop();
            source->SystemBackdrop = backdrop;
            connectedAfterSet = backdrop->ConnectedCount;
            sameBackdrop = ControlHelper::AreSameObject(source->SystemBackdrop, backdrop);
            rootMatches = backdrop->ConnectedXamlRoot != nullptr && ControlHelper::AreSameObject(backdrop->ConnectedXamlRoot, grid->XamlRoot);
            source->SystemBackdrop = backdrop;
            connectedAfterSecondSet = backdrop->ConnectedCount;
            disconnectedBeforeClear = backdrop->DisconnectedCount;
            source->SystemBackdrop = nullptr;
            disconnectedAfterClear = backdrop->DisconnectedCount;
            backdropNullAfterClear = source->SystemBackdrop == nullptr;
            targetsMatch = backdrop->ConnectedTarget != nullptr && ControlHelper::AreSameObject(backdrop->ConnectedTarget, backdrop->DisconnectedTarget);
        });

        VERIFY_SUCCEEDED(activateHr);
        auto reports = [&iids](REFIID iid) { return std::find(iids.begin(), iids.end(), iid) != iids.end(); };
        LOG_OUTPUT(L"GetIids reported %u interfaces.", static_cast<unsigned>(iids.size()));
        VERIFY_IS_TRUE(reports(__uuidof(ABI::Microsoft::UI::Xaml::Hosting::IDesktopWindowXamlSource)));
        VERIFY_IS_TRUE(reports(__uuidof(ABI::Microsoft::UI::Xaml::Hosting::IDesktopWindowXamlSource2)));
        VERIFY_IS_TRUE(reports(__uuidof(ABI::Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop)));
        VERIFY_IS_TRUE(reports(__uuidof(ABI::Windows::Foundation::IClosable)));
        VERIFY_ARE_EQUAL(0, failedQIs);
        VERIFY_IS_TRUE(contentNull);
        VERIFY_IS_TRUE(brushNull);

        VERIFY_IS_TRUE(defaultBackdropNull);
        VERIFY_ARE_EQUAL(1, connectedAfterSet);
        VERIFY_IS_TRUE(sameBackdrop);
        VERIFY_IS_TRUE(rootMatches);
        VERIFY_ARE_EQUAL(1, connectedAfterSecondSet);
        VERIFY_ARE_EQUAL(0, disconnectedBeforeClear);
        VERIFY_ARE_EQUAL(1, disconnectedAfterClear);
        VERIFY_IS_TRUE(backdropNullAfterClear);
        VERIFY_IS_TRUE(targetsMatch);
    }

    void DesktopWindowXamlSourceLifetimeIntegrationTests::VerifyMembersOfClosedSource()
    {
        TestCleanupWrapper cleanup;
        LoadMainWindowContent();

        std::vector<xaml_hosting::DesktopWindowXamlSource^> sources(1);
        std::vector<HWND> windows;
        auto closeAll = wil::scope_exit([&]() { CloseOnUIThreadNoThrow(sources, windows); });

        DisableErrorReportingScopeGuard expectedErrors;
        RunOnUIThread([&]()
        {
            HWND hwnd = CreateHostWindow(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, WS_POPUP, 40, 40, 260, 180);
            windows.push_back(hwnd);
            ::ShowWindow(hwnd, SW_SHOWNOACTIVATE);

            auto source = ref new xaml_hosting::DesktopWindowXamlSource();
            sources[0] = source;
            source->Initialize(WindowIdOf(hwnd));
            source->Content = ref new xaml_controls::Grid();
            auto backdrop = ref new DwxsLifetimeTrackingBackdrop();
            source->SystemBackdrop = backdrop;
            delete source; // IClosable.Close

            // Each member is logged before it is used, so the log names the one that ends the process.
            LOG_OUTPUT(L"Closed source: Content");
            VERIFY_IS_NULL(source->Content);
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { source->Content = nullptr; }));
            VERIFY_ARE_EQUAL(c_eUnexpected, CaptureHResult([&]() { source->Content = ref new xaml_controls::Grid(); }));

            LOG_OUTPUT(L"Closed source: SystemBackdrop");
            auto lateBackdrop = ref new DwxsLifetimeTrackingBackdrop();
            VERIFY_IS_NULL(source->SystemBackdrop);
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { source->SystemBackdrop = nullptr; }));
            VERIFY_ARE_EQUAL(c_eUnexpected, CaptureHResult([&]() { source->SystemBackdrop = lateBackdrop; }));
            VERIFY_ARE_EQUAL(1, backdrop->DisconnectedCount);
            VERIFY_ARE_EQUAL(0, lateBackdrop->ConnectedCount);

            LOG_OUTPUT(L"Closed source: ICompositionSupportsSystemBackdrop.SystemBackdrop");
            auto target = safe_cast<Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^>(source);
            Microsoft::WRL::ComPtr<ABI::Windows::UI::Composition::ICompositionBrush> brush = Microsoft::WRL::Make<CompositionBrushDouble>();
            VERIFY_IS_NULL(target->SystemBackdrop);
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { target->SystemBackdrop = nullptr; }));
            VERIFY_ARE_EQUAL(c_eUnexpected, CaptureHResult([&]() { target->SystemBackdrop = reinterpret_cast<::Windows::UI::Composition::CompositionBrush^>(brush.Get()); }));

            LOG_OUTPUT(L"Closed source: ShouldConstrainPopupsToWorkArea");
            VERIFY_IS_TRUE(source->ShouldConstrainPopupsToWorkArea);
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { source->ShouldConstrainPopupsToWorkArea = false; }));
            VERIFY_IS_TRUE(source->ShouldConstrainPopupsToWorkArea);

            LOG_OUTPUT(L"Closed source: HasFocus, NavigateFocus, SiteBridge, Initialize");
            VERIFY_IS_FALSE(source->HasFocus);
            VERIFY_IS_FALSE(source->NavigateFocus(ref new xaml_hosting::XamlSourceFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason::First))->WasFocusMoved);
            VERIFY_IS_NULL(source->SiteBridge);
            VERIFY_ARE_EQUAL(c_eUnexpected, CaptureHResult([&]() { source->Initialize(WindowIdOf(hwnd)); }));

            LOG_OUTPUT(L"Closed source: GotFocus, TakeFocusRequested");
            auto gotFocus = CreateSafeEventRegistration(xaml_hosting::DesktopWindowXamlSource, GotFocus);
            gotFocus.Attach(source, []() {});
            gotFocus.Detach();
            auto takeFocusRequested = CreateSafeEventRegistration(xaml_hosting::DesktopWindowXamlSource, TakeFocusRequested);
            takeFocusRequested.Attach(source, []() {});
            takeFocusRequested.Detach();

            LOG_OUTPUT(L"Closed source: Close");
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { delete source; }));
        });
    }

} } } } } }
