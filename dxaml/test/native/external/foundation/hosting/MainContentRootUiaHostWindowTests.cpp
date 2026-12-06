// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "MainContentRootUiaHostWindowTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include "TestEvent.h"
#include "WaitForDebugger.h"
#include <UIAutomation.h>

// The main UIA host window can only be created and observed through IXamlTestHooks (GetUIAWindow,
// SetMockUIAClientsListening), and TestServices, which wraps it, is not available in Win32Explicit.
#include <HostingCoverageXamlTestHooks.h>
#include <HostingCoverageTestHelpers.h>

using namespace Microsoft::UI;
using namespace Microsoft::UI::Dispatching;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Hosting;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace Private::Infrastructure;
using namespace Platform;

#pragma warning(disable:4698)   // DispatcherQueueController::ShutdownQueue is for evaluation purposes only.

#include "XamlIslandTestUtil.h"

namespace Microsoft::UI::Xaml::Tests::Foundation::Hosting {

namespace
{
    using AbiDependencyObject = ::ABI::Microsoft::UI::Xaml::IDependencyObject;
    namespace automation = ::Microsoft::UI::Xaml::Automation;
    namespace automation_peers = ::Microsoft::UI::Xaml::Automation::Peers;

    const wchar_t c_windowClassName[] = L"MainContentRootUiaHostWindowTests_WindowClass";
    const wchar_t c_buttonName[] = L"UIA host window test button";

    bool ListenerExists(automation_peers::AutomationEvents eventId)
    {
        return automation_peers::AutomationPeer::ListenerExists(eventId);
    }

    class ScopedVariant
    {
    public:
        ScopedVariant() { ::VariantInit(&value); }
        ~ScopedVariant() { ::VariantClear(&value); }
        ScopedVariant(const ScopedVariant&) = delete;
        ScopedVariant& operator=(const ScopedVariant&) = delete;

        VARIANT value;
    };

    void VerifyInt32Property(IRawElementProviderSimple* provider, PROPERTYID propertyId, LONG expected, const wchar_t* message)
    {
        ScopedVariant property;
        const HRESULT hr = provider->GetPropertyValue(propertyId, &property.value);
        LOG_OUTPUT(L"GetPropertyValue(%d): hr=0x%08X vt=%d", propertyId, hr, static_cast<int>(property.value.vt));
        VERIFY_SUCCEEDED(hr);
        VERIFY_ARE_EQUAL(static_cast<VARTYPE>(VT_I4), property.value.vt);
        VERIFY_ARE_EQUAL(expected, property.value.lVal, message);
    }

    // Runs everything that needs Xaml objects. They are all released when this returns, before Xaml shuts down; only
    // the host window provider is handed back, to be checked after the shutdown.
    void ExerciseMainWindowUiaHost(HWND hwnd, wrl::ComPtr<IRawElementProviderSimple>& hostWindowProvider)
    {
        auto hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
        VERIFY_IS_NOT_NULL(hooks.Get(), L"IXamlTestHooks should be available once Xaml runs on this thread.");
        if (!hooks)
        {
            return;
        }

        // A Button that is not in any tree: its content root falls back to the main (non-island) content root.
        auto button = ref new xaml_controls::Button();
        automation::AutomationProperties::SetName(button, ref new Platform::String(c_buttonName));
        automation_peers::AutomationPeer^ peer = automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
        VERIFY_IS_NOT_NULL(peer);
        if (peer == nullptr)
        {
            return;
        }

        LOG_OUTPUT(L"Before the main UIA host window exists, a peer has no UIA provider and no listener is reported.");
        {
            wrl::ComPtr<IRawElementProviderFragment> fragment;
            const HRESULT hr = reinterpret_cast<IInspectable*>(peer)->QueryInterface(IID_PPV_ARGS(&fragment));
            LOG_OUTPUT(L"QI(IRawElementProviderFragment) without a host window: 0x%08X", hr);
            VERIFY_ARE_EQUAL(E_NOINTERFACE, hr);
            VERIFY_IS_NULL(fragment.Get());
        }
        VERIFY_IS_FALSE(ListenerExists(automation_peers::AutomationEvents::PropertyChanged));

        LOG_OUTPUT(L"Creating the main UIA host window for the test hwnd.");
        auto buttonObject = CastHatTo<AbiDependencyObject>(button);
        VERIFY_IS_NOT_NULL(buttonObject.Get());
        if (!buttonObject)
        {
            return;
        }

        IInspectable* firstWindowNoRef = nullptr;
        HRESULT hr = hooks->GetUIAWindow(buttonObject.Get(), hwnd, &firstWindowNoRef);
        LOG_OUTPUT(L"GetUIAWindow (Button): hr=0x%08X window=%p", hr, firstWindowNoRef);
        VERIFY_SUCCEEDED(hr);
        VERIFY_IS_NOT_NULL(firstWindowNoRef);
        if (FAILED(hr) || firstWindowNoRef == nullptr)
        {
            return;
        }

        // The hook does not add a reference; take one through the provider interface.
        wrl::ComPtr<IRawElementProviderSimple> windowProvider;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(firstWindowNoRef)->QueryInterface(IID_PPV_ARGS(&windowProvider)));
        if (!windowProvider)
        {
            return;
        }
        hostWindowProvider = windowProvider;

        auto otherElement = CastHatTo<AbiDependencyObject>(ref new xaml_controls::TextBlock());
        VERIFY_IS_NOT_NULL(otherElement.Get());
        if (!otherElement)
        {
            return;
        }
        IInspectable* secondWindowNoRef = nullptr;
        hr = hooks->GetUIAWindow(otherElement.Get(), hwnd, &secondWindowNoRef);
        LOG_OUTPUT(L"GetUIAWindow (TextBlock): hr=0x%08X window=%p", hr, secondWindowNoRef);
        VERIFY_SUCCEEDED(hr);
        VERIFY_ARE_EQUAL(IdentityOf(windowProvider.Get()), IdentityOf(secondWindowNoRef),
            L"The main content root should keep a single UIA host window.");

        VerifyInt32Property(windowProvider.Get(), UIA_ControlTypePropertyId, UIA_WindowControlTypeId, L"A host window for an hwnd should be a Window.");
        {
            ProviderOptions options = ProviderOptions_ClientSideProvider;
            VERIFY_SUCCEEDED(windowProvider->get_ProviderOptions(&options));
            VERIFY_IS_TRUE((static_cast<int>(options) & static_cast<int>(ProviderOptions_ServerSideProvider)) != 0);

            wrl::ComPtr<IRawElementProviderSimple> hostProvider;
            VERIFY_SUCCEEDED(windowProvider->get_HostRawElementProvider(&hostProvider));
            VERIFY_IS_NOT_NULL(hostProvider.Get(), L"An hwnd-based host window should expose the hwnd's host provider.");
        }

        LOG_OUTPUT(L"With the host window, the peer gets an element provider.");
        {
            wrl::ComPtr<IRawElementProviderFragment> fragment;
            hr = reinterpret_cast<IInspectable*>(peer)->QueryInterface(IID_PPV_ARGS(&fragment));
            LOG_OUTPUT(L"QI(IRawElementProviderFragment) with a host window: 0x%08X", hr);
            VERIFY_SUCCEEDED(hr);
            VERIFY_IS_NOT_NULL(fragment.Get());

            wrl::ComPtr<IRawElementProviderSimple> elementProvider;
            if (fragment)
            {
                VERIFY_SUCCEEDED(fragment.As(&elementProvider));
            }
            if (elementProvider)
            {
                VERIFY_ARE_NOT_EQUAL(IdentityOf(windowProvider.Get()), IdentityOf(elementProvider.Get()));

                ScopedVariant name;
                VERIFY_SUCCEEDED(elementProvider->GetPropertyValue(UIA_NamePropertyId, &name.value));
                VERIFY_ARE_EQUAL(static_cast<VARTYPE>(VT_BSTR), name.value.vt);
                VERIFY_ARE_EQUAL(WEX::Common::String(c_buttonName), WEX::Common::String(name.value.vt == VT_BSTR ? name.value.bstrVal : L"<not a string>"));

                VerifyInt32Property(elementProvider.Get(), UIA_ControlTypePropertyId, UIA_ButtonControlTypeId, L"The element provider should describe the Button.");
            }
        }

        LOG_OUTPUT(L"Listeners are reported once mock UIA clients are enabled.");
        VERIFY_IS_FALSE(ListenerExists(automation_peers::AutomationEvents::PropertyChanged), L"No UIA client subscribed to the new host window.");
        // The mock flag belongs to this thread's Xaml core, which this test shuts down before the thread exits, so it
        // cannot leak into later tests. ClearMockUIAClientsListening is not used: the test hook sets the flag instead of
        // clearing it. Once that hook clears the flag, this test can call it here and verify that ListenerExists
        // returns false again.
        hooks->SetMockUIAClientsListening();
        VERIFY_IS_TRUE(ListenerExists(automation_peers::AutomationEvents::PropertyChanged));
        VERIFY_IS_TRUE(ListenerExists(automation_peers::AutomationEvents::StructureChanged));
    }

    void RunMainWindowUiaHostScenario()
    {
        VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

        WNDCLASSEXW windowClass = {};
        windowClass.cbSize = sizeof(windowClass);
        windowClass.lpfnWndProc = DefWindowProcW;
        windowClass.lpszClassName = c_windowClassName;
        const ATOM windowClassAtom = ::RegisterClassExW(&windowClass);
        VERIFY_ARE_NOT_EQUAL(static_cast<ATOM>(0), windowClassAtom);
        if (windowClassAtom == 0)
        {
            return;
        }
        auto unregisterWindowClass = wil::scope_exit([windowClassAtom]()
        {
            ::UnregisterClassW(MAKEINTATOM(windowClassAtom), nullptr);
        });

        // Not shown: the window only gives the UIA host window an hwnd.
        const HWND hwnd = ::CreateWindowExW(0, MAKEINTATOM(windowClassAtom), L"MainContentRootUiaHostWindowTests",
            WS_OVERLAPPEDWINDOW, 0, 0, 300, 300, nullptr, nullptr, nullptr, nullptr);
        VERIFY_IS_NOT_NULL(hwnd);
        if (hwnd == nullptr)
        {
            return;
        }
        auto destroyWindow = wil::scope_exit([hwnd]()
        {
            ::DestroyWindow(hwnd);
        });

        DispatcherQueueController^ dispatcherQueueController = DispatcherQueueController::CreateOnCurrentThread();
        WindowsXamlManager^ xamlManager = nullptr;
        wrl::ComPtr<IRawElementProviderSimple> hostWindowProvider;

        try
        {
            xamlManager = WindowsXamlManager::InitializeForCurrentThread();
            ExerciseMainWindowUiaHost(hwnd, hostWindowProvider);
        }
        catch (Platform::Exception^ e)
        {
            WEX::Logging::Log::Error(WEX::Common::String().Format(L"Unexpected exception 0x%08X", e->HResult));
        }
        catch (...)
        {
            LOG_OUTPUT(L"The scenario ended early.");
        }

        // Shutting Xaml down on this thread disconnects and deinitializes the main UIA host window.
        try
        {
            if (xamlManager != nullptr)
            {
                CloseObject(xamlManager);
                xamlManager = nullptr;
            }
            DrainMessageQueue();
        }
        catch (...)
        {
            WEX::Logging::Log::Warning(L"Closing the WindowsXamlManager failed.");
        }

        try
        {
            dispatcherQueueController->ShutdownQueue();
        }
        catch (...)
        {
            WEX::Logging::Log::Warning(L"Shutting down the DispatcherQueue failed.");
        }
        dispatcherQueueController = nullptr;

        if (hostWindowProvider)
        {
            ScopedVariant controlType;
            const HRESULT hr = hostWindowProvider->GetPropertyValue(UIA_ControlTypePropertyId, &controlType.value);
            LOG_OUTPUT(L"Host window GetPropertyValue after shutdown: hr=0x%08X vt=%d", hr, static_cast<int>(controlType.value.vt));
            VERIFY_ARE_EQUAL(static_cast<HRESULT>(UIA_E_ELEMENTNOTAVAILABLE), hr, L"A disconnected host window should report that its element is not available.");
            VERIFY_ARE_EQUAL(static_cast<VARTYPE>(VT_EMPTY), controlType.value.vt);

            // Without a Xaml core on the thread, Xaml types can't be activated there, so the static test-hooks
            // accessor fails with a wrong-thread error instead of returning hooks.
            ::Microsoft::UI::Xaml::DxamlCoreTestHooks^ coreHooks = nullptr;
            const HRESULT hooksHr = CallAndGetHResult([&coreHooks]()
            {
                coreHooks = ::Microsoft::UI::Xaml::DxamlCoreTestHooks::GetForCurrentThread();
            });
            ClearRestrictedErrorInfo();
            LOG_OUTPUT(L"DxamlCoreTestHooks::GetForCurrentThread after shutdown: hr=0x%08X hooks=%d", hooksHr, static_cast<int>(coreHooks != nullptr));
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, hooksHr, L"Xaml should have shut down on this thread.");
            VERIFY_IS_NULL(coreHooks);
        }
    }
}

bool MainContentRootUiaHostWindowTests::TestSetup()
{
    WaitForDebugger();
    return true;
}

void MainContentRootUiaHostWindowTests::MainWindowUiaHostProviderLifecycleOnDedicatedThread()
{
    TestCleanupWrapper cleanup([]()
    {
        // TestServices is unavailable in Win32Explicit; the test's UI thread shuts its Xaml down and destroys its window
        // and window class before it exits.
    });

    auto uiThread = RunOnNewThread([]()
    {
        try
        {
            RunMainWindowUiaHostScenario();
        }
        catch (Platform::Exception^ e)
        {
            WEX::Logging::Log::Error(WEX::Common::String().Format(L"Unexpected exception on the UI thread: 0x%08X", e->HResult));
        }
        catch (...)
        {
            // A failed VERIFY has already logged its error.
            LOG_OUTPUT(L"The UI thread ended early.");
        }
    });

    WaitForSingleObjectWithTimeout(uiThread, 120000);
}

}
