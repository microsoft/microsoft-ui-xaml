// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>
#include "ApplicationCoverageABITests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <DisableErrorReportingScopeGuard.h>
#include <wrl/wrappers/corewrappers.h>
#include <wil/result_macros.h>

#undef GetCurrentTime

#include <Microsoft.UI.Xaml.h>
#include <microsoft.ui.xaml.private.h>
#include <windows.applicationmodel.activation.h>
#include <HostingCoverageTestHelpers.h>
#include <PublicApiCallEventTestHelpers.h>
#include "TraceConsumerSession.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;
using namespace WEX::Logging;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Activation {

bool ApplicationCoverageABITests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool ApplicationCoverageABITests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool ApplicationCoverageABITests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

// The WPF test host creates the process's Application itself (a default Application, not a derived one), so these
// tests drive that existing Application.Current through its ABI interfaces.
namespace
{
    namespace abi_xaml = ::ABI::Microsoft::UI::Xaml;
    namespace abi_hosting = ::ABI::Microsoft::UI::Xaml::Hosting;
    namespace abi_activation = ::ABI::Windows::ApplicationModel::Activation;
    using ::Microsoft::WRL::ComPtr;
    using ::Microsoft::WRL::Wrappers::HStringReference;

    ComPtr<abi_xaml::IApplication> GetCurrentApplication()
    {
        ComPtr<abi_xaml::IApplicationStatics> statics;
        VERIFY_SUCCEEDED(::RoGetActivationFactory(
            HStringReference(RuntimeClass_Microsoft_UI_Xaml_Application).Get(),
            IID_PPV_ARGS(&statics)));

        ComPtr<abi_xaml::IApplication> application;
        if (statics)
        {
            VERIFY_SUCCEEDED(statics->get_Current(&application));
        }
        return application;
    }

    WEX::Common::String GuidToString(REFIID iid)
    {
        wchar_t buffer[40] = {};
        std::ignore = ::StringFromGUID2(iid, buffer, ARRAYSIZE(buffer));
        return WEX::Common::String(buffer);
    }

    // A WindowCreatedEventArgs the app did not get from XAML; counts reads of its Window.
    class WindowCreatedEventArgsDouble final
        : public ::Microsoft::WRL::RuntimeClass<abi_xaml::IWindowCreatedEventArgs, ::Microsoft::WRL::FtmBase>
    {
        InspectableClass(nullptr /*internal*/, BaseTrust);

    public:
        IFACEMETHOD(get_Window)(abi_xaml::IWindow** value) override
        {
            ++m_reads;
            *value = nullptr;
            return E_NOTIMPL;
        }

        int Reads() const { return m_reads; }

    private:
        std::atomic<int> m_reads{ 0 };
    };

    // A BackgroundActivatedEventArgs the app did not get from CoreApplication; counts reads of its TaskInstance.
    class BackgroundActivatedEventArgsDouble final
        : public ::Microsoft::WRL::RuntimeClass<abi_activation::IBackgroundActivatedEventArgs, ::Microsoft::WRL::FtmBase>
    {
        InspectableClass(nullptr /*internal*/, BaseTrust);

    public:
        IFACEMETHOD(get_TaskInstance)(::ABI::Windows::ApplicationModel::Background::IBackgroundTaskInstance** value) override
        {
            ++m_reads;
            *value = nullptr;
            return E_NOTIMPL;
        }

        int Reads() const { return m_reads; }

    private:
        std::atomic<int> m_reads{ 0 };
    };
}

void ApplicationCoverageABITests::ApplicationInspectableSurfaceAnswersEveryReportedInterface()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }

        ComPtr<IInspectable> inspectable;
        VERIFY_SUCCEEDED(application.As(&inspectable));
        IUnknown* const identity = IdentityOf(application.Get());
        VERIFY_IS_NOT_NULL(identity);
        if (!inspectable || !identity)
        {
            return;
        }

        ::Microsoft::WRL::Wrappers::HString className;
        VERIFY_ARE_EQUAL(S_OK, inspectable->GetRuntimeClassName(className.GetAddressOf()));
        const wchar_t* classNameText = className.GetRawBuffer(nullptr);
        LOG_OUTPUT(L"Application.Current runtime class name: %s", classNameText);
        VERIFY_ARE_EQUAL(WEX::Common::String(RuntimeClass_Microsoft_UI_Xaml_Application), WEX::Common::String(classNameText));

        ULONG iidCount = 0;
        IID* iids = nullptr;
        const HRESULT getIidsResult = inspectable->GetIids(&iidCount, &iids);
        auto freeIids = wil::scope_exit([&]()
        {
            ::CoTaskMemFree(iids);
        });
        VERIFY_ARE_EQUAL(S_OK, getIidsResult);
        VERIFY_IS_NOT_NULL(iids);
        VERIFY_IS_TRUE(iidCount > 0, L"GetIids should report at least one interface.");
        if (FAILED(getIidsResult) || !iids)
        {
            return;
        }
        const std::vector<IID> reported(iids, iids + iidCount);

        // Every reported interface is answered, and answers with the Application's identity.
        for (const IID& iid : reported)
        {
            LOG_OUTPUT(L"GetIids reports %s", static_cast<const wchar_t*>(GuidToString(iid)));
            ComPtr<IUnknown> answered;
            VERIFY_ARE_EQUAL(S_OK, identity->QueryInterface(iid, reinterpret_cast<void**>(answered.GetAddressOf())));
            VERIFY_IS_NOT_NULL(answered.Get());
            VERIFY_ARE_EQUAL(identity, IdentityOf(answered.Get()), L"A reported interface should have the Application's identity.");
        }

        // The Application runtime class interfaces that the object answers are the ones it reports.
        const std::array<std::pair<IID, const wchar_t*>, 3> runtimeClassInterfaces =
        {{
            { __uuidof(abi_xaml::IApplication), L"IApplication" },
            { __uuidof(abi_xaml::IApplication2), L"IApplication2" },
            { __uuidof(abi_xaml::IApplication3), L"IApplication3" },
        }};
        for (const auto& runtimeClassInterface : runtimeClassInterfaces)
        {
            ComPtr<IUnknown> answered;
            const HRESULT queryResult = identity->QueryInterface(runtimeClassInterface.first, reinterpret_cast<void**>(answered.GetAddressOf()));
            const bool isReported = std::any_of(reported.begin(), reported.end(), [&](const IID& iid) { return InlineIsEqualGUID(iid, runtimeClassInterface.first) != FALSE; });
            LOG_OUTPUT(L"%s: QueryInterface 0x%08X, reported %d", runtimeClassInterface.second, queryResult, isReported ? 1 : 0);
            VERIFY_ARE_EQUAL(S_OK, queryResult);
            VERIFY_IS_TRUE(isReported, L"An Application runtime class interface that the object answers should be reported by GetIids.");
            VERIFY_ARE_EQUAL(identity, IdentityOf(answered.Get()));
        }

        // The overridable interfaces that a derived Application implements must be answered by the base Application.
        ComPtr<abi_xaml::IApplicationOverrides> overrides;
        VERIFY_SUCCEEDED(application.As(&overrides));
        ComPtr<abi_xaml::IApplicationOverridesFeature_UwpSupportApi> uwpOverrides;
        VERIFY_SUCCEEDED(application.As(&uwpOverrides));
        VERIFY_ARE_EQUAL(identity, IdentityOf(uwpOverrides.Get()));

        // The feature-gated UWP-support interface is answered with the Application's identity (whether GetIids lists it
        // is not part of its contract).
        ComPtr<abi_xaml::IApplicationFeature_UwpSupportApi> uwpSupport;
        VERIFY_SUCCEEDED(application.As(&uwpSupport));
        VERIFY_ARE_EQUAL(identity, IdentityOf(uwpSupport.Get()));

        // An interface outside the Application's surface is refused and nothing is returned.
        ComPtr<abi_xaml::IUIElement> notAnElement;
        VERIFY_ARE_EQUAL(E_NOINTERFACE, application.As(&notAnElement));
        VERIFY_IS_NULL(notAnElement.Get());
    });
}

void ApplicationCoverageABITests::ApplicationOverridesValidateArgsAndDefaultsSucceed()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }

        ComPtr<abi_xaml::IApplicationOverridesFeature_UwpSupportApi> overrides;
        VERIFY_SUCCEEDED(application.As(&overrides));
        if (!overrides)
        {
            return;
        }

        LOG_OUTPUT(L"Null args are rejected.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, overrides->OnWindowCreated(nullptr));
        ClearRestrictedErrorInfo();
        VERIFY_ARE_EQUAL(E_INVALIDARG, overrides->OnBackgroundActivated(nullptr));
        ClearRestrictedErrorInfo();

        LOG_OUTPUT(L"The default implementations succeed for valid args and don't keep them.");
        auto windowCreatedArgs = ::Microsoft::WRL::Make<WindowCreatedEventArgsDouble>();
        const ULONG windowCreatedReferencesBefore = GetReferenceCount(windowCreatedArgs.Get());
        VERIFY_ARE_EQUAL(S_OK, overrides->OnWindowCreated(windowCreatedArgs.Get()));
        VERIFY_ARE_EQUAL(windowCreatedReferencesBefore, GetReferenceCount(windowCreatedArgs.Get()), L"OnWindowCreated should not keep the args.");

        auto backgroundActivatedArgs = ::Microsoft::WRL::Make<BackgroundActivatedEventArgsDouble>();
        const ULONG backgroundActivatedReferencesBefore = GetReferenceCount(backgroundActivatedArgs.Get());
        VERIFY_ARE_EQUAL(S_OK, overrides->OnBackgroundActivated(backgroundActivatedArgs.Get()));
        VERIFY_ARE_EQUAL(backgroundActivatedReferencesBefore, GetReferenceCount(backgroundActivatedArgs.Get()), L"OnBackgroundActivated should not keep the args.");

        LOG_OUTPUT(L"Reads of WindowCreatedEventArgs.Window: %d, of BackgroundActivatedEventArgs.TaskInstance: %d",
            windowCreatedArgs->Reads(), backgroundActivatedArgs->Reads());

        VERIFY_ARE_EQUAL(IdentityOf(application.Get()), IdentityOf(GetCurrentApplication().Get()),
            L"Calling the overridables should not change Application.Current.");
    });
}

void ApplicationCoverageABITests::PrivateApplicationSurfaceIslandRootSyncWindowAndShutdownModel()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }

        ComPtr<abi_xaml::IFrameworkApplicationPrivate> applicationPrivate;
        VERIFY_SUCCEEDED(application.As(&applicationPrivate));
        if (!applicationPrivate)
        {
            return;
        }

        LOG_OUTPUT(L"CreateIslandRoot and RemoveIsland.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, applicationPrivate->CreateIslandRoot(nullptr), L"A null out pointer should be rejected.");
        ClearRestrictedErrorInfo();

        // The islands are registered with the XAML core until RemoveIsland, so remove any that a failed verification
        // left behind before they are released.
        ComPtr<abi_hosting::IXamlIslandRoot> firstIsland;
        ComPtr<abi_hosting::IXamlIslandRoot> secondIsland;
        auto removeIslands = wil::scope_exit([&]()
        {
            if (firstIsland)
            {
                std::ignore = applicationPrivate->RemoveIsland(firstIsland.Get());
                firstIsland.Reset();
            }
            if (secondIsland)
            {
                std::ignore = applicationPrivate->RemoveIsland(secondIsland.Get());
                secondIsland.Reset();
            }
        });

        VERIFY_ARE_EQUAL(S_OK, applicationPrivate->CreateIslandRoot(&firstIsland));
        VERIFY_ARE_EQUAL(S_OK, applicationPrivate->CreateIslandRoot(&secondIsland));
        VERIFY_IS_NOT_NULL(firstIsland.Get());
        VERIFY_IS_NOT_NULL(secondIsland.Get());
        if (!firstIsland || !secondIsland)
        {
            return;
        }
        VERIFY_ARE_NOT_EQUAL(IdentityOf(firstIsland.Get()), IdentityOf(secondIsland.Get()), L"Each call should create a new island.");

        VERIFY_ARE_EQUAL(E_INVALIDARG, applicationPrivate->RemoveIsland(nullptr));
        ClearRestrictedErrorInfo();

        const HRESULT removeFirstResult = applicationPrivate->RemoveIsland(firstIsland.Get());
        firstIsland.Reset();
        const HRESULT removeSecondResult = applicationPrivate->RemoveIsland(secondIsland.Get());
        secondIsland.Reset();
        VERIFY_ARE_EQUAL(S_OK, removeFirstResult);
        VERIFY_ARE_EQUAL(S_OK, removeSecondResult);

        LOG_OUTPUT(L"SetSynchronizationWindow.");
        VERIFY_ARE_EQUAL(E_NOTIMPL, applicationPrivate->SetSynchronizationWindow(0));
        VERIFY_ARE_EQUAL(E_NOTIMPL, applicationPrivate->SetSynchronizationWindow(0x12345678));
        ClearRestrictedErrorInfo();

        LOG_OUTPUT(L"ShutdownModel.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, applicationPrivate->get_ShutdownModel(nullptr));
        ClearRestrictedErrorInfo();

        abi_xaml::ShutdownModel original = static_cast<abi_xaml::ShutdownModel>(0);
        VERIFY_SUCCEEDED(applicationPrivate->get_ShutdownModel(&original));
        LOG_OUTPUT(L"Initial ShutdownModel: %d", static_cast<int>(original));
        // The test host doesn't change the Application's default ShutdownModel.
        VERIFY_ARE_EQUAL(static_cast<int>(abi_xaml::ShutdownModel_Version2), static_cast<int>(original));
        if (original != abi_xaml::ShutdownModel_Version2)
        {
            return;
        }

        // The host's teardown depends on its ShutdownModel, so put the original value back whatever happens.
        auto restoreShutdownModel = wil::scope_exit([&]()
        {
            std::ignore = applicationPrivate->put_ShutdownModel(original);
        });

        for (const int invalidValue : { 0, 3 })
        {
            VERIFY_ARE_EQUAL(E_INVALIDARG, applicationPrivate->put_ShutdownModel(static_cast<abi_xaml::ShutdownModel>(invalidValue)));
            ClearRestrictedErrorInfo();

            abi_xaml::ShutdownModel afterInvalid = static_cast<abi_xaml::ShutdownModel>(0);
            VERIFY_SUCCEEDED(applicationPrivate->get_ShutdownModel(&afterInvalid));
            VERIFY_ARE_EQUAL(static_cast<int>(original), static_cast<int>(afterInvalid), L"An invalid ShutdownModel should leave the value unchanged.");
        }

        const abi_xaml::ShutdownModel other = abi_xaml::ShutdownModel_Version1;
        abi_xaml::ShutdownModel roundTripped = static_cast<abi_xaml::ShutdownModel>(0);
        VERIFY_ARE_EQUAL(S_OK, applicationPrivate->put_ShutdownModel(other));
        VERIFY_SUCCEEDED(applicationPrivate->get_ShutdownModel(&roundTripped));
        VERIFY_ARE_EQUAL(static_cast<int>(other), static_cast<int>(roundTripped));

        VERIFY_ARE_EQUAL(S_OK, applicationPrivate->put_ShutdownModel(original));
        VERIFY_SUCCEEDED(applicationPrivate->get_ShutdownModel(&roundTripped));
        VERIFY_ARE_EQUAL(static_cast<int>(original), static_cast<int>(roundTripped));
    });
}

void ApplicationCoverageABITests::UwpSupportPropertiesAndPlmRemovalOnUIThread()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }

        ComPtr<abi_xaml::IApplicationFeature_UwpSupportApi> uwpSupport;
        VERIFY_SUCCEEDED(application.As(&uwpSupport));
        if (!uwpSupport)
        {
            return;
        }

        LOG_OUTPUT(L"RequiresPointerMode.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, uwpSupport->get_RequiresPointerMode(nullptr), L"A null out pointer should be rejected.");
        ClearRestrictedErrorInfo();

        abi_xaml::ApplicationRequiresPointerMode firstRead = static_cast<abi_xaml::ApplicationRequiresPointerMode>(-1);
        abi_xaml::ApplicationRequiresPointerMode secondRead = static_cast<abi_xaml::ApplicationRequiresPointerMode>(-1);
        VERIFY_ARE_EQUAL(S_OK, uwpSupport->get_RequiresPointerMode(&firstRead));
        VERIFY_ARE_EQUAL(S_OK, uwpSupport->get_RequiresPointerMode(&secondRead));
        LOG_OUTPUT(L"RequiresPointerMode: %d", static_cast<int>(firstRead));
        // The test host doesn't change the Application's default.
        VERIFY_ARE_EQUAL(static_cast<int>(abi_xaml::ApplicationRequiresPointerMode_Auto), static_cast<int>(firstRead));
        VERIFY_ARE_EQUAL(static_cast<int>(firstRead), static_cast<int>(secondRead), L"Reading the property should not change it.");

        LOG_OUTPUT(L"Removing Suspending registrations that were never made.");
        ::EventRegistrationToken unknownToken = {};
        unknownToken.value = 0x0C0FFEE5;
        VERIFY_ARE_EQUAL(S_OK, uwpSupport->remove_Suspending(unknownToken));
        ::EventRegistrationToken zeroToken = {};
        VERIFY_ARE_EQUAL(S_OK, uwpSupport->remove_Suspending(zeroToken));

        abi_xaml::ApplicationRequiresPointerMode afterRemove = static_cast<abi_xaml::ApplicationRequiresPointerMode>(-1);
        VERIFY_ARE_EQUAL(S_OK, uwpSupport->get_RequiresPointerMode(&afterRemove));
        VERIFY_ARE_EQUAL(static_cast<int>(firstRead), static_cast<int>(afterRemove));
    });
}

void ApplicationCoverageABITests::ApplicationThreadAffinityFromNonUIThread()
{
    TestCleanupWrapper cleanup;

    abi_xaml::DispatcherShutdownMode uiThreadMode = static_cast<abi_xaml::DispatcherShutdownMode>(-1);
    IUnknown* uiThreadIdentity = nullptr;
    RunOnUIThread([&]()
    {
        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }

        uiThreadIdentity = IdentityOf(application.Get());
        ComPtr<abi_xaml::IApplication3> application3;
        VERIFY_SUCCEEDED(application.As(&application3));
        if (application3)
        {
            VERIFY_ARE_EQUAL(S_OK, application3->get_DispatcherShutdownMode(&uiThreadMode));
        }
    });
    VERIFY_IS_NOT_NULL(uiThreadIdentity);
    if (!uiThreadIdentity)
    {
        return;
    }
    LOG_OUTPUT(L"DispatcherShutdownMode on the UI thread: %d", static_cast<int>(uiThreadMode));
    // The test host's Application runs with explicit shutdown, the Xaml core's default.
    VERIFY_ARE_EQUAL(static_cast<int>(abi_xaml::DispatcherShutdownMode_OnExplicitShutdown), static_cast<int>(uiThreadMode));

    const abi_xaml::DispatcherShutdownMode otherMode = abi_xaml::DispatcherShutdownMode_OnLastWindowClose;

    // A regression that let the off-thread write succeed must not leave the process-wide Application in another
    // shutdown mode for the later tests (closing a Window could then shut the host's dispatcher down), so the UI
    // thread's value is put back whatever happens.
    auto restoreShutdownMode = wil::scope_exit([uiThreadMode]()
    {
        try
        {
            RunOnUIThread([uiThreadMode]()
            {
                auto application = GetCurrentApplication();
                ComPtr<abi_xaml::IApplication3> application3;
                abi_xaml::DispatcherShutdownMode current = uiThreadMode;
                if (application && SUCCEEDED(application.As(&application3)) &&
                    SUCCEEDED(application3->get_DispatcherShutdownMode(&current)) && current != uiThreadMode)
                {
                    std::ignore = application3->put_DispatcherShutdownMode(uiThreadMode);
                }
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Restoring DispatcherShutdownMode on the UI thread failed.");
        }
    });

    // The worker shares only owned state, so it is safe even if the wait times out and the thread is detached. It
    // doesn't verify anything itself: a failed verification would throw on a thread that has no handler for it.
    struct OffThreadObservation
    {
        HRESULT initializeResult = E_PENDING;
        HRESULT currentResult = E_PENDING;
        bool sameIdentity = false;
        HRESULT getModeResult = E_PENDING;
        HRESULT putModeResult = E_PENDING;
        Event completed;
    };
    auto observation = std::make_shared<OffThreadObservation>();
    const uintptr_t expectedIdentity = reinterpret_cast<uintptr_t>(uiThreadIdentity);

    std::thread worker([observation, expectedIdentity, otherMode]()
    {
        observation->initializeResult = ::RoInitialize(RO_INIT_MULTITHREADED);
        {
            ComPtr<abi_xaml::IApplicationStatics> statics;
            ComPtr<abi_xaml::IApplication> application;
            observation->currentResult = ::RoGetActivationFactory(
                HStringReference(RuntimeClass_Microsoft_UI_Xaml_Application).Get(), IID_PPV_ARGS(&statics));
            if (SUCCEEDED(observation->currentResult))
            {
                observation->currentResult = statics->get_Current(&application);
            }

            ComPtr<abi_xaml::IApplication3> application3;
            if (application)
            {
                ComPtr<IUnknown> identity;
                if (SUCCEEDED(application.As(&identity)))
                {
                    observation->sameIdentity = (reinterpret_cast<uintptr_t>(identity.Get()) == expectedIdentity);
                }
                std::ignore = application.As(&application3);
            }

            if (application3)
            {
                abi_xaml::DispatcherShutdownMode mode = abi_xaml::DispatcherShutdownMode_OnExplicitShutdown;
                observation->getModeResult = application3->get_DispatcherShutdownMode(&mode);
                observation->putModeResult = application3->put_DispatcherShutdownMode(otherMode);
            }
            ClearRestrictedErrorInfo();
        }
        if (SUCCEEDED(observation->initializeResult))
        {
            ::RoUninitialize();
        }
        observation->completed.Set();
    });

    const bool completed = observation->completed.WaitForNoThrow(std::chrono::seconds(30));
    if (completed)
    {
        worker.join();
    }
    else
    {
        worker.detach();
    }
    VERIFY_IS_TRUE(completed, L"The worker thread should finish.");
    if (!completed)
    {
        return;
    }

    LOG_OUTPUT(L"Off the UI thread: RoInitialize 0x%08X, Current 0x%08X, same identity %d, get 0x%08X, put 0x%08X",
        observation->initializeResult, observation->currentResult, observation->sameIdentity ? 1 : 0,
        observation->getModeResult, observation->putModeResult);
    VERIFY_SUCCEEDED(observation->initializeResult);
    VERIFY_ARE_EQUAL(S_OK, observation->currentResult);
    VERIFY_IS_TRUE(observation->sameIdentity, L"Application.Current should be the same object on every thread.");
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, observation->getModeResult);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, observation->putModeResult);

    RunOnUIThread([&]()
    {
        auto application = GetCurrentApplication();
        ComPtr<abi_xaml::IApplication3> application3;
        if (application)
        {
            VERIFY_SUCCEEDED(application.As(&application3));
        }
        VERIFY_IS_NOT_NULL(application3.Get());
        if (application3)
        {
            abi_xaml::DispatcherShutdownMode after = static_cast<abi_xaml::DispatcherShutdownMode>(-1);
            VERIFY_ARE_EQUAL(S_OK, application3->get_DispatcherShutdownMode(&after));
            VERIFY_ARE_EQUAL(static_cast<int>(uiThreadMode), static_cast<int>(after), L"The rejected write should not change the UI thread's value.");
        }
    });
}

void ApplicationCoverageABITests::SecondApplicationActivationIsRejected()
{
    TestCleanupWrapper cleanup;

    // The rejection is an expected, traced failure.
    DisableErrorReportingScopeGuard disableErrorReporting;

    RunOnUIThread([]()
    {
        auto applicationBefore = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(applicationBefore.Get());
        if (!applicationBefore)
        {
            return;
        }
        const auto identityBefore = IdentityOf(applicationBefore.Get());
        VERIFY_IS_NOT_NULL(identityBefore);
        ComPtr<abi_xaml::IDebugSettings> debugSettingsBefore;
        VERIFY_SUCCEEDED(applicationBefore->get_DebugSettings(&debugSettingsBefore));

        LOG_OUTPUT(L"Activating a second Application.");
        ComPtr<IInspectable> activated;
        const HRESULT activateResult = ::RoActivateInstance(
            HStringReference(RuntimeClass_Microsoft_UI_Xaml_Application).Get(), &activated);
        ClearRestrictedErrorInfo();
        LOG_OUTPUT(L"RoActivateInstance returned 0x%08X", activateResult);
        VERIFY_ARE_EQUAL(E_UNEXPECTED, activateResult);
        VERIFY_IS_NULL(activated.Get());

        LOG_OUTPUT(L"Creating a second Application through its factory.");
        ComPtr<abi_xaml::IApplicationFactory> factory;
        VERIFY_SUCCEEDED(::RoGetActivationFactory(
            HStringReference(RuntimeClass_Microsoft_UI_Xaml_Application).Get(), IID_PPV_ARGS(&factory)));
        if (factory)
        {
            ComPtr<abi_xaml::IApplication> created;
            const HRESULT createResult = factory->CreateInstance(nullptr /*baseInterface*/, nullptr /*innerInterface*/, &created);
            ClearRestrictedErrorInfo();
            LOG_OUTPUT(L"IApplicationFactory.CreateInstance returned 0x%08X", createResult);
            VERIFY_ARE_EQUAL(E_UNEXPECTED, createResult);
            VERIFY_IS_NULL(created.Get());
        }

        auto applicationAfter = GetCurrentApplication();
        VERIFY_ARE_EQUAL(identityBefore, IdentityOf(applicationAfter.Get()), L"Application.Current should be unchanged.");
        if (applicationAfter)
        {
            ComPtr<abi_xaml::IDebugSettings> debugSettingsAfter;
            VERIFY_SUCCEEDED(applicationAfter->get_DebugSettings(&debugSettingsAfter));
            VERIFY_IS_NOT_NULL(debugSettingsAfter.Get());
            VERIFY_ARE_EQUAL(IdentityOf(debugSettingsBefore.Get()), IdentityOf(debugSettingsAfter.Get()),
                L"The existing Application should keep its DebugSettings.");
        }
    });
}

void ApplicationCoverageABITests::EnableFailFastOnStowedExceptionTogglesDebugSetting()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }

        ComPtr<abi_xaml::IDebugSettings> debugSettings;
        VERIFY_SUCCEEDED(application->get_DebugSettings(&debugSettings));
        ComPtr<abi_xaml::IFrameworkApplicationStaticsPrivate> staticsPrivate;
        VERIFY_SUCCEEDED(::RoGetActivationFactory(
            HStringReference(RuntimeClass_Microsoft_UI_Xaml_Application).Get(), IID_PPV_ARGS(&staticsPrivate)));
        if (!debugSettings || !staticsPrivate)
        {
            return;
        }

        BOOLEAN original = TRUE;
        VERIFY_SUCCEEDED(debugSettings->get_FailFastOnErrors(&original));
        VERIFY_IS_FALSE(!!original, L"The test host should not run with FailFastOnErrors on.");
        if (original)
        {
            return;
        }

        HRESULT enableResult = E_PENDING;
        HRESULT readResult = E_PENDING;
        BOOLEAN whileEnabled = FALSE;
        {
            // While the flag is on, any stowed error on any thread fails the process fast. Nothing else runs between
            // turning it on and restoring it, and the restore runs even if something here throws.
            auto restore = wil::scope_exit([&]()
            {
                try
                {
                    std::ignore = debugSettings->put_FailFastOnErrors(original);
                }
                catch (...)
                {
                }
            });
            enableResult = staticsPrivate->EnableFailFastOnStowedException();
            readResult = debugSettings->get_FailFastOnErrors(&whileEnabled);
        }

        BOOLEAN afterRestore = TRUE;
        VERIFY_SUCCEEDED(debugSettings->get_FailFastOnErrors(&afterRestore));

        LOG_OUTPUT(L"EnableFailFastOnStowedException 0x%08X; FailFastOnErrors while enabled %d (read 0x%08X), after restore %d",
            enableResult, whileEnabled, readResult, afterRestore);
        VERIFY_ARE_EQUAL(S_OK, enableResult);
        VERIFY_ARE_EQUAL(S_OK, readResult);
        VERIFY_IS_TRUE(!!whileEnabled, L"EnableFailFastOnStowedException should turn FailFastOnErrors on.");
        VERIFY_IS_FALSE(!!afterRestore, L"Turning FailFastOnErrors off again should be observed.");
    });
}

void ApplicationCoverageABITests::ApplicationApiCallsEmitPublicApiCallEvents()
{
    TestCleanupWrapper cleanup;

    // The null-argument calls are expected, traced failures.
    DisableErrorReportingScopeGuard disableErrorReporting;

    ComPtr<abi_xaml::IFrameworkApplicationPrivate> applicationPrivate;
    ComPtr<abi_xaml::IApplicationOverridesFeature_UwpSupportApi> overrides;
    ComPtr<abi_xaml::IDebugSettings> debugSettings;
    auto releaseAbi = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow(applicationPrivate, overrides, debugSettings); });
    bool ready = false;
    RunOnUIThread([&]()
    {
        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }
        VERIFY_SUCCEEDED(application.As(&applicationPrivate));
        VERIFY_SUCCEEDED(application.As(&overrides));
        VERIFY_SUCCEEDED(application->get_DebugSettings(&debugSettings));
        BOOLEAN failFastOnErrors = TRUE;
        if (debugSettings)
        {
            VERIFY_SUCCEEDED(debugSettings->get_FailFastOnErrors(&failFastOnErrors));
        }
        VERIFY_IS_FALSE(!!failFastOnErrors, L"The test host should not run with FailFastOnErrors on.");
        ready = applicationPrivate && overrides && debugSettings && !failFastOnErrors;
    });
    ComPtr<abi_xaml::IFrameworkApplicationStaticsPrivate> staticsPrivate;
    VERIFY_SUCCEEDED(::RoGetActivationFactory(
        HStringReference(RuntimeClass_Microsoft_UI_Xaml_Application).Get(), IID_PPV_ARGS(&staticsPrivate)));
    if (!ready || !staticsPrivate)
    {
        return;
    }

    // Each generated Application method writes a PublicApiCall start event with HR 0 before it runs and a stop event
    // with its HRESULT when it returns, while the Xaml provider is enabled.
    TraceConsumerSession traceSession(WINDOWS_UI_XAML_ETW_PROVIDER);
    TraceConsumer::EnableTracingByEventId(ApiFunctionCallStart_value);

    std::vector<std::pair<std::wstring, bool>> observations;
    const auto expectApiCallEvent = [&](const wchar_t* label, Platform::String^ criteria, const std::function<void()>& action)
    {
        observations.emplace_back(label, ObservePublicApiCall(label, criteria, action));
    };

    HRESULT createResult = E_PENDING;
    HRESULT removeResult = E_PENDING;
    expectApiCallEvent(L"CreateIslandRoot", PublicApiCallCriteria(L"FrameworkApplication_CreateIslandRoot", S_OK), [&]()
    {
        RunOnUIThread([&]()
        {
            ComPtr<abi_hosting::IXamlIslandRoot> island;
            createResult = applicationPrivate->CreateIslandRoot(&island);
            if (island)
            {
                removeResult = applicationPrivate->RemoveIsland(island.Get());
            }
        });
    });

    HRESULT windowCreatedResult = S_OK;
    expectApiCallEvent(L"OnWindowCreated(null)", PublicApiCallCriteria(L"FrameworkApplication_OnWindowCreated", E_INVALIDARG), [&]()
    {
        RunOnUIThread([&]()
        {
            windowCreatedResult = overrides->OnWindowCreated(nullptr);
            ClearRestrictedErrorInfo();
        });
    });

    HRESULT backgroundActivatedResult = S_OK;
    expectApiCallEvent(L"OnBackgroundActivated(null)", PublicApiCallCriteria(L"FrameworkApplication_OnBackgroundActivated", E_INVALIDARG), [&]()
    {
        RunOnUIThread([&]()
        {
            backgroundActivatedResult = overrides->OnBackgroundActivated(nullptr);
            ClearRestrictedErrorInfo();
        });
    });

    HRESULT syncWindowResult = S_OK;
    expectApiCallEvent(L"SetSynchronizationWindow", PublicApiCallCriteria(L"FrameworkApplication_SetSynchronizationWindow", E_NOTIMPL), [&]()
    {
        RunOnUIThread([&]()
        {
            syncWindowResult = applicationPrivate->SetSynchronizationWindow(0);
            ClearRestrictedErrorInfo();
        });
    });

    HRESULT enableFailFastResult = E_PENDING;
    expectApiCallEvent(L"EnableFailFastOnStowedException", PublicApiCallCriteria(L"FrameworkApplication_EnableFailFastOnStowedException", S_OK), [&]()
    {
        RunOnUIThread([&]()
        {
            // While the flag is on, any stowed error fails the process fast, so it is turned off again right away,
            // even if something here throws.
            auto restore = wil::scope_exit([&]()
            {
                std::ignore = debugSettings->put_FailFastOnErrors(FALSE);
            });
            enableFailFastResult = staticsPrivate->EnableFailFastOnStowedException();
        });
    });

    traceSession.Stop();

    LOG_OUTPUT(L"CreateIslandRoot 0x%08X (RemoveIsland 0x%08X), OnWindowCreated 0x%08X, OnBackgroundActivated 0x%08X, SetSynchronizationWindow 0x%08X, EnableFailFastOnStowedException 0x%08X",
        createResult, removeResult, windowCreatedResult, backgroundActivatedResult, syncWindowResult, enableFailFastResult);
    VERIFY_ARE_EQUAL(S_OK, createResult);
    VERIFY_ARE_EQUAL(S_OK, removeResult);
    VERIFY_ARE_EQUAL(E_INVALIDARG, windowCreatedResult);
    VERIFY_ARE_EQUAL(E_INVALIDARG, backgroundActivatedResult);
    VERIFY_ARE_EQUAL(E_NOTIMPL, syncWindowResult);
    VERIFY_ARE_EQUAL(S_OK, enableFailFastResult);

    RunOnUIThread([&]()
    {
        BOOLEAN failFastOnErrors = TRUE;
        VERIFY_SUCCEEDED(debugSettings->get_FailFastOnErrors(&failFastOnErrors));
        VERIFY_IS_FALSE(!!failFastOnErrors, L"FailFastOnErrors should be off again.");
    });

    for (const auto& observation : observations)
    {
        VERIFY_IS_TRUE(observation.second, observation.first.c_str());
    }
}

void ApplicationCoverageABITests::SuspendingAndBackgroundHandlersRegisterOffTheUIThread()
{
    TestCleanupWrapper cleanup;

    // The worker shares only owned state, so it is safe even if the wait times out and the thread is detached. It
    // doesn't verify anything itself: a failed verification would throw on a thread that has no handler for it.
    struct Registration
    {
        HRESULT addResult = E_PENDING;
        EventRegistrationToken token = {};
        HRESULT removeResult = E_PENDING;
    };
    struct OffThreadObservation
    {
        HRESULT initializeResult = E_PENDING;
        HRESULT applicationResult = E_PENDING;
        Registration suspending;
        Registration secondSuspending;
        Registration resuming;
        Registration leavingBackground;
        Registration enteredBackground;
        Event completed;
    };
    auto observation = std::make_shared<OffThreadObservation>();

    std::thread worker([observation]()
    {
        namespace wrl = ::Microsoft::WRL;
        namespace abi_model = ::ABI::Windows::ApplicationModel;
        using AgileFlags = wrl::RuntimeClassFlags<wrl::ClassicCom>;

        observation->initializeResult = ::RoInitialize(RO_INIT_MULTITHREADED);
        {
            ComPtr<abi_xaml::IApplicationStatics> statics;
            ComPtr<abi_xaml::IApplication> application;
            ComPtr<abi_xaml::IApplicationFeature_UwpSupportApi> uwpSupport;
            observation->applicationResult = ::RoGetActivationFactory(
                HStringReference(RuntimeClass_Microsoft_UI_Xaml_Application).Get(), IID_PPV_ARGS(&statics));
            if (SUCCEEDED(observation->applicationResult))
            {
                observation->applicationResult = statics->get_Current(&application);
            }
            if (SUCCEEDED(observation->applicationResult))
            {
                observation->applicationResult = application.As(&uwpSupport);
            }

            if (uwpSupport)
            {
                auto suspendingHandler = wrl::Callback<wrl::Implements<AgileFlags, abi_xaml::ISuspendingEventHandler, wrl::FtmBase>>(
                    [](IInspectable*, abi_model::ISuspendingEventArgs*) { return S_OK; });
                auto resumingHandler = wrl::Callback<wrl::Implements<AgileFlags, ::ABI::Windows::Foundation::IEventHandler<IInspectable*>, wrl::FtmBase>>(
                    [](IInspectable*, IInspectable*) { return S_OK; });
                auto leavingBackgroundHandler = wrl::Callback<wrl::Implements<AgileFlags, abi_xaml::ILeavingBackgroundEventHandler, wrl::FtmBase>>(
                    [](IInspectable*, abi_model::ILeavingBackgroundEventArgs*) { return S_OK; });
                auto enteredBackgroundHandler = wrl::Callback<wrl::Implements<AgileFlags, abi_xaml::IEnteredBackgroundEventHandler, wrl::FtmBase>>(
                    [](IInspectable*, abi_model::IEnteredBackgroundEventArgs*) { return S_OK; });

                auto& o = *observation;
                o.suspending.addResult = uwpSupport->add_Suspending(suspendingHandler.Get(), &o.suspending.token);
                o.secondSuspending.addResult = uwpSupport->add_Suspending(suspendingHandler.Get(), &o.secondSuspending.token);
                o.resuming.addResult = uwpSupport->add_Resuming(resumingHandler.Get(), &o.resuming.token);
                o.leavingBackground.addResult = uwpSupport->add_LeavingBackground(leavingBackgroundHandler.Get(), &o.leavingBackground.token);
                o.enteredBackground.addResult = uwpSupport->add_EnteredBackground(enteredBackgroundHandler.Get(), &o.enteredBackground.token);

                // Only registrations that were made are removed, so the process-wide Application keeps no handler.
                const auto removeRegistration = [](Registration& registration, const std::function<HRESULT(EventRegistrationToken)>& call)
                {
                    if (SUCCEEDED(registration.addResult))
                    {
                        registration.removeResult = call(registration.token);
                    }
                };
                removeRegistration(o.suspending, [&](EventRegistrationToken t) { return uwpSupport->remove_Suspending(t); });
                removeRegistration(o.secondSuspending, [&](EventRegistrationToken t) { return uwpSupport->remove_Suspending(t); });
                removeRegistration(o.resuming, [&](EventRegistrationToken t) { return uwpSupport->remove_Resuming(t); });
                removeRegistration(o.leavingBackground, [&](EventRegistrationToken t) { return uwpSupport->remove_LeavingBackground(t); });
                removeRegistration(o.enteredBackground, [&](EventRegistrationToken t) { return uwpSupport->remove_EnteredBackground(t); });
            }
            ClearRestrictedErrorInfo();
        }
        if (SUCCEEDED(observation->initializeResult))
        {
            ::RoUninitialize();
        }
        observation->completed.Set();
    });

    const bool completed = observation->completed.WaitForNoThrow(std::chrono::seconds(30));
    if (completed)
    {
        worker.join();
    }
    else
    {
        worker.detach();
    }
    VERIFY_IS_TRUE(completed, L"The worker thread should finish.");
    if (!completed)
    {
        return;
    }

    VERIFY_SUCCEEDED(observation->initializeResult);
    VERIFY_ARE_EQUAL(S_OK, observation->applicationResult);

    const std::pair<const wchar_t*, const Registration*> registrations[] = {
        { L"Suspending", &observation->suspending },
        { L"Suspending (second handler)", &observation->secondSuspending },
        { L"Resuming", &observation->resuming },
        { L"LeavingBackground", &observation->leavingBackground },
        { L"EnteredBackground", &observation->enteredBackground },
    };
    for (const auto& [name, registration] : registrations)
    {
        LOG_OUTPUT(L"%s: add 0x%08X, token %lld, remove 0x%08X", name, registration->addResult,
            registration->token.value, registration->removeResult);
        VERIFY_ARE_EQUAL(S_OK, registration->addResult, name);
        VERIFY_ARE_NOT_EQUAL(0LL, registration->token.value, name);
        VERIFY_ARE_EQUAL(S_OK, registration->removeResult, name);
    }
    VERIFY_ARE_NOT_EQUAL(observation->suspending.token.value, observation->secondSuspending.token.value,
        L"Each registration should get its own token.");
}

void ApplicationCoverageABITests::RequestedThemeIsNotSettableAfterAppXamlLoaded()
{
    TestCleanupWrapper cleanup;

    // The rejection is an expected, traced failure.
    DisableErrorReportingScopeGuard disableErrorReporting;

    RunOnUIThread([]()
    {
        const HRESULT c_notSupported = static_cast<HRESULT>(0x80131515L);   // E_NOT_SUPPORTED

        auto application = GetCurrentApplication();
        VERIFY_IS_NOT_NULL(application.Get());
        if (!application)
        {
            return;
        }

        abi_xaml::ApplicationTheme original = abi_xaml::ApplicationTheme_Light;
        VERIFY_ARE_EQUAL(S_OK, application->get_RequestedTheme(&original));
        const abi_xaml::ApplicationTheme other = (original == abi_xaml::ApplicationTheme_Light)
            ? abi_xaml::ApplicationTheme_Dark
            : abi_xaml::ApplicationTheme_Light;

        // If the setter ever accepted the value, the host's theme is put back for the later tests.
        auto restore = wil::scope_exit([&]()
        {
            abi_xaml::ApplicationTheme current = original;
            if (SUCCEEDED(application->get_RequestedTheme(&current)) && current != original)
            {
                std::ignore = application->put_RequestedTheme(original);
            }
        });

        const HRESULT putResult = application->put_RequestedTheme(other);
        ClearRestrictedErrorInfo();
        abi_xaml::ApplicationTheme after = other;
        VERIFY_ARE_EQUAL(S_OK, application->get_RequestedTheme(&after));
        LOG_OUTPUT(L"RequestedTheme %d; put_RequestedTheme(%d) returned 0x%08X; RequestedTheme afterwards %d",
            static_cast<int>(original), static_cast<int>(other), putResult, static_cast<int>(after));

        VERIFY_ARE_EQUAL(c_notSupported, putResult);
        VERIFY_ARE_EQUAL(static_cast<int>(original), static_cast<int>(after), L"The rejected value should not be applied.");
    });
}
} } } } } }
