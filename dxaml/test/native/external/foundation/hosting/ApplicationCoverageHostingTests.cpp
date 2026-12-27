// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ApplicationCoverageHostingTests.h"
#include <XamlTailored.h>
#include <Microsoft.UI.Dispatching.h>
#include <Microsoft.UI.Xaml.h>
#include <windows.applicationmodel.activation.h>
#include <windows.applicationmodel.core.h>
#include <TestCleanupWrapper.h>
#include "TestEvent.h"
#include "WaitForDebugger.h"
#include <HostingCoverageTestHelpers.h>
#include <wrl/wrappers/corewrappers.h>
#include <roerrorapi.h>
#include <array>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <tuple>
#include <vector>

using namespace Microsoft::UI;
using namespace Microsoft::UI::Dispatching;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Hosting;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace Private::Infrastructure;
using namespace Platform;

namespace wrl = Microsoft::WRL;

#pragma warning(disable:4698)   // DispatcherQueueController::ShutdownQueue is for evaluation purposes only.

#include "XamlIslandTestUtil.h"

namespace Microsoft::UI::Xaml::Tests::Foundation::Hosting {

namespace
{
    // The Application overrides that the recording Application below observes.
    enum class AppOverride : size_t
    {
        OnLaunched,
        OnActivated,
        OnSearchActivated,
        OnShareTargetActivated,
        OnFileActivated,
        OnFileOpenPickerActivated,
        OnFileSavePickerActivated,
        OnCachedFileUpdaterActivated,
        Count
    };

    const wchar_t* GetAppOverrideName(AppOverride value)
    {
        static const std::array<const wchar_t*, static_cast<size_t>(AppOverride::Count)> names =
        {
            L"OnLaunched",
            L"OnActivated",
            L"OnSearchActivated",
            L"OnShareTargetActivated",
            L"OnFileActivated",
            L"OnFileOpenPickerActivated",
            L"OnFileSavePickerActivated",
            L"OnCachedFileUpdaterActivated",
        };
        return names[static_cast<size_t>(value)];
    }
}

// An app-derived Application that records which of its overrides Xaml calls, and with which args. OnLaunched can be
// made to throw, as an app whose launch fails.
ref class ApplicationCoverage_RecordingApp sealed : public Microsoft::UI::Xaml::Application
{
public:
    ApplicationCoverage_RecordingApp()
    {
        LOG_OUTPUT(L"    > [ApplicationCoverage_RecordingApp] ctor called.");
    }

    void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnLaunched, args != nullptr ? args->UWPLaunchActivatedEventArgs : nullptr);
        m_lastLaunchArguments = (args != nullptr) ? args->Arguments : nullptr;
        if (m_retainFirstLaunchArgs && m_firstLaunchArgs == nullptr && args != nullptr)
        {
            m_firstLaunchArgs = args->UWPLaunchActivatedEventArgs;
        }

        if (m_failLaunch)
        {
            LOG_OUTPUT(L"    > [ApplicationCoverage_RecordingApp] OnLaunched throws E_ACCESSDENIED.");
            throw ref new Platform::AccessDeniedException();
        }
    }

    void OnActivated(::Windows::ApplicationModel::Activation::IActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnActivated, args);
    }

    void OnSearchActivated(::Windows::ApplicationModel::Activation::SearchActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnSearchActivated, args);
    }

    void OnShareTargetActivated(::Windows::ApplicationModel::Activation::ShareTargetActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnShareTargetActivated, args);
    }

    void OnFileActivated(::Windows::ApplicationModel::Activation::FileActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnFileActivated, args);
    }

    void OnFileOpenPickerActivated(::Windows::ApplicationModel::Activation::FileOpenPickerActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnFileOpenPickerActivated, args);
    }

    void OnFileSavePickerActivated(::Windows::ApplicationModel::Activation::FileSavePickerActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnFileSavePickerActivated, args);
    }

    void OnCachedFileUpdaterActivated(::Windows::ApplicationModel::Activation::CachedFileUpdaterActivatedEventArgs^ args) override
    {
        Record(AppOverride::OnCachedFileUpdaterActivated, args);
    }

internal:
    int CallCount(AppOverride which)
    {
        return m_callCounts[static_cast<size_t>(which)];
    }

    IUnknown* LastArgsIdentity(AppOverride which)
    {
        return m_lastArgs[static_cast<size_t>(which)];
    }

    Platform::String^ LastLaunchArguments()
    {
        return m_lastLaunchArguments;
    }

    void SetLaunchFailure(bool fail)
    {
        m_failLaunch = fail;
    }

    // Keeps the UWPLaunchActivatedEventArgs of the first OnLaunched, which Xaml raises while it starts, for inspection.
    void RetainFirstLaunchArgs()
    {
        m_retainFirstLaunchArgs = true;
    }

    ::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs^ FirstLaunchArgs()
    {
        return m_firstLaunchArgs;
    }

    void ReleaseFirstLaunchArgs()
    {
        m_firstLaunchArgs = nullptr;
    }

    void ResetRecords()
    {
        m_callCounts.fill(0);
        m_lastArgs.fill(nullptr);
        m_lastLaunchArguments = nullptr;
    }

private:
    void Record(AppOverride which, Platform::Object^ args)
    {
        ++m_callCounts[static_cast<size_t>(which)];
        m_lastArgs[static_cast<size_t>(which)] = IdentityOf(args);
    }

    std::array<int, static_cast<size_t>(AppOverride::Count)> m_callCounts {};
    std::array<IUnknown*, static_cast<size_t>(AppOverride::Count)> m_lastArgs {};
    Platform::String^ m_lastLaunchArguments;
    ::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs^ m_firstLaunchArgs;
    bool m_retainFirstLaunchArgs {false};
    bool m_failLaunch {false};
};

// Microsoft.UI.Xaml.FrameworkView is driven by CoreApplication in a UWP process. These tests play CoreApplication's role
// with test doubles for the view and the activation args, as ActivationABITests does, so that activations reach the
// derived Application through FrameworkView. Initialize and Activated run on the test's UI thread. Uninitialize tears
// down the calling thread's Xaml state, so it runs on a dedicated thread that never had any.
namespace
{
    namespace abi_core = ::ABI::Windows::ApplicationModel::Core;
    namespace abi_activation = ::ABI::Windows::ApplicationModel::Activation;
    namespace abi_foundation = ::ABI::Windows::Foundation;
    using ::Microsoft::WRL::ComPtr;
    using ::Microsoft::WRL::Wrappers::HStringReference;

    using ActivatedHandler = abi_foundation::ITypedEventHandler<abi_core::CoreApplicationView*, abi_activation::IActivatedEventArgs*>;

    const INT64 c_registrationToken = 0x0A11C0DE12345678;
    const wchar_t c_launchArguments[] = L"/application-coverage-test";

    // Plays a secondary CoreApplicationView that owns the Activated event.
    class CoreApplicationViewDouble final
        : public ::Microsoft::WRL::RuntimeClass<abi_core::ICoreApplicationView, ::Microsoft::WRL::FtmBase>
    {
        InspectableClass(nullptr /*internal*/, BaseTrust);

    public:
        IFACEMETHOD(get_CoreWindow)(ABI::Windows::UI::Core::ICoreWindow** value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        IFACEMETHOD(add_Activated)(ActivatedHandler* handler, ::EventRegistrationToken* token) override
        {
            std::lock_guard<std::mutex> guard(m_lock);
            m_handler = handler;
            token->value = c_registrationToken;
            return S_OK;
        }

        IFACEMETHOD(remove_Activated)(::EventRegistrationToken token) override
        {
            std::lock_guard<std::mutex> guard(m_lock);
            ++m_removeActivatedCalls;
            if (token.value == c_registrationToken)
            {
                m_handler.Reset();
            }
            return S_OK;
        }

        IFACEMETHOD(get_IsMain)(boolean* value) override
        {
            *value = FALSE;
            return S_OK;
        }

        IFACEMETHOD(get_IsHosted)(boolean* value) override
        {
            *value = FALSE;
            return S_OK;
        }

        int RemoveActivatedCalls() { std::lock_guard<std::mutex> guard(m_lock); return m_removeActivatedCalls; }
        ComPtr<ActivatedHandler> GetHandler() { std::lock_guard<std::mutex> guard(m_lock); return m_handler; }

        // The handler wraps a raw FrameworkView pointer, so drop it before the FrameworkView goes away.
        void DropHandler() { std::lock_guard<std::mutex> guard(m_lock); m_handler.Reset(); }

    private:
        std::mutex m_lock;
        int m_removeActivatedCalls = 0;
        ComPtr<ActivatedHandler> m_handler;
    };

    // Activation args that implement every typed args interface FrameworkView knows about.
    class ActivatedEventArgsDouble final
        : public ::Microsoft::WRL::RuntimeClass<
            abi_activation::IActivatedEventArgs,
            abi_activation::ILaunchActivatedEventArgs,
            abi_activation::ISearchActivatedEventArgs,
            abi_activation::IShareTargetActivatedEventArgs,
            abi_activation::IFileActivatedEventArgs,
            abi_activation::IFileOpenPickerActivatedEventArgs,
            abi_activation::IFileSavePickerActivatedEventArgs,
            abi_activation::ICachedFileUpdaterActivatedEventArgs,
            ::Microsoft::WRL::FtmBase>
    {
        InspectableClass(nullptr /*internal*/, BaseTrust);

    public:
        explicit ActivatedEventArgsDouble(abi_activation::ActivationKind kind)
            : m_kind(kind)
        {
        }

        // IActivatedEventArgs
        IFACEMETHOD(get_Kind)(abi_activation::ActivationKind* value) override
        {
            *value = m_kind;
            return S_OK;
        }

        IFACEMETHOD(get_PreviousExecutionState)(abi_activation::ApplicationExecutionState* value) override
        {
            *value = abi_activation::ApplicationExecutionState_NotRunning;
            return S_OK;
        }

        IFACEMETHOD(get_SplashScreen)(abi_activation::ISplashScreen** value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        // ILaunchActivatedEventArgs
        IFACEMETHOD(get_Arguments)(HSTRING* value) override
        {
            return ::WindowsCreateString(c_launchArguments, ARRAYSIZE(c_launchArguments) - 1, value);
        }

        IFACEMETHOD(get_TileId)(HSTRING* value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        // ISearchActivatedEventArgs
        IFACEMETHOD(get_QueryText)(HSTRING* value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        IFACEMETHOD(get_Language)(HSTRING* value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        // IShareTargetActivatedEventArgs
        IFACEMETHOD(get_ShareOperation)(ABI::Windows::ApplicationModel::DataTransfer::ShareTarget::IShareOperation** value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        // IFileActivatedEventArgs
        IFACEMETHOD(get_Files)(__FIVectorView_1_Windows__CStorage__CIStorageItem** value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        IFACEMETHOD(get_Verb)(HSTRING* value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        // IFileOpenPickerActivatedEventArgs
        IFACEMETHOD(get_FileOpenPickerUI)(ABI::Windows::Storage::Pickers::Provider::IFileOpenPickerUI** value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        // IFileSavePickerActivatedEventArgs
        IFACEMETHOD(get_FileSavePickerUI)(ABI::Windows::Storage::Pickers::Provider::IFileSavePickerUI** value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

        // ICachedFileUpdaterActivatedEventArgs
        IFACEMETHOD(get_CachedFileUpdaterUI)(ABI::Windows::Storage::Provider::ICachedFileUpdaterUI** value) override
        {
            *value = nullptr;
            return E_NOTIMPL;
        }

    private:
        abi_activation::ActivationKind m_kind;
    };

    // Calls Uninitialize on a new thread that has no Xaml. The thread only shares owned state, so it is safe even if
    // the wait times out and the thread is detached. Returns false on a timeout, when the call may still be in flight.
    bool TryUninitializeOnDedicatedThread(const ComPtr<abi_core::IFrameworkView>& frameworkView, HRESULT* result)
    {
        struct UninitializeResult
        {
            HRESULT hr = E_PENDING;
            Event completed;
        };

        auto shared = std::make_shared<UninitializeResult>();
        std::thread worker([frameworkView, shared]()
        {
            shared->hr = frameworkView->Uninitialize();
            shared->completed.Set();
        });

        const bool completed = shared->completed.WaitForNoThrow(std::chrono::seconds(30));
        if (completed)
        {
            worker.join();
            *result = shared->hr;
        }
        else
        {
            worker.detach();
        }
        return completed;
    }

    // Owns a FrameworkView that is initialized on the current (Xaml) thread. If the test ends before Uninitialize, the
    // destructor uninitializes it on a dedicated thread, drops the view's Activated handler (it wraps a raw
    // FrameworkView pointer) and releases the FrameworkView, without throwing.
    class FrameworkViewOnCurrentThread
    {
    public:
        explicit FrameworkViewOnCurrentThread(CoreApplicationViewDouble* view)
            : m_view(view)
        {
            ComPtr<IInspectable> instance;
            VERIFY_SUCCEEDED(::RoActivateInstance(HStringReference(RuntimeClass_Microsoft_UI_Xaml_FrameworkView).Get(), &instance));
            if (instance)
            {
                VERIFY_SUCCEEDED(instance.As(&m_frameworkView));
            }
        }

        FrameworkViewOnCurrentThread(const FrameworkViewOnCurrentThread&) = delete;
        FrameworkViewOnCurrentThread& operator=(const FrameworkViewOnCurrentThread&) = delete;

        ~FrameworkViewOnCurrentThread()
        {
            try
            {
                if (m_frameworkView && m_uninitializePending)
                {
                    LOG_OUTPUT(L"The test ended before FrameworkView.Uninitialize; uninitializing during cleanup.");
                    HRESULT result = E_PENDING;
                    if (!TryUninitializeOnDedicatedThread(m_frameworkView, &result))
                    {
                        WEX::Logging::Log::Warning(L"FrameworkView.Uninitialize did not complete during cleanup.");
                    }
                }
                m_view->DropHandler();
                m_frameworkView.Reset();
            }
            catch (...)
            {
                WEX::Logging::Log::Warning(L"FrameworkView cleanup failed.");
            }
        }

        bool IsValid() const { return m_frameworkView != nullptr; }

        HRESULT Initialize()
        {
            m_uninitializePending = true;
            return m_frameworkView->Initialize(m_view.Get());
        }

        HRESULT Uninitialize()
        {
            // Not retried during cleanup: after a timeout the call may still be running.
            m_uninitializePending = false;

            HRESULT result = E_PENDING;
            const bool completed = TryUninitializeOnDedicatedThread(m_frameworkView, &result);
            VERIFY_IS_TRUE(completed, L"FrameworkView.Uninitialize should complete on the dedicated thread.");
            return result;
        }

    private:
        ComPtr<CoreApplicationViewDouble> m_view;
        ComPtr<abi_core::IFrameworkView> m_frameworkView;
        bool m_uninitializePending = false;
    };

    struct ActivationObservation
    {
        HRESULT invokeResult = E_PENDING;
        ULONG argsReferencesBefore = 0;
        ULONG argsReferencesAfter = 0;
        ComPtr<IUnknown> argsIdentity;
    };

    // Raises, on the current thread, the Activated event that the FrameworkView registered with the view.
    ActivationObservation RaiseActivated(CoreApplicationViewDouble* view, abi_activation::ActivationKind kind)
    {
        ActivationObservation observation;
        auto args = ::Microsoft::WRL::Make<ActivatedEventArgsDouble>(kind);
        ComPtr<abi_activation::IActivatedEventArgs> activatedArgs(args.Get());
        VERIFY_SUCCEEDED(activatedArgs.As(&observation.argsIdentity));

        ComPtr<ActivatedHandler> handler = view->GetHandler();
        VERIFY_IS_NOT_NULL(handler.Get(), L"The FrameworkView should have registered an Activated handler.");

        observation.argsReferencesBefore = GetReferenceCount(activatedArgs.Get());
        observation.invokeResult = handler->Invoke(view, activatedArgs.Get());
        observation.argsReferencesAfter = GetReferenceCount(activatedArgs.Get());

        if (FAILED(observation.invokeResult))
        {
            // Take the failure's error info off the thread, as the event source would.
            ClearRestrictedErrorInfo();
        }
        return observation;
    }

    struct HostedApplication
    {
        ApplicationCoverage_RecordingApp^ application;
        WindowsXamlManager^ manager;
    };

    // Closes the thread's WindowsXamlManager, shuts down its DispatcherQueue (which shuts Xaml down) and releases the
    // Application, so the next test starts without an Application. Doesn't throw.
    void TearDownHostedApplication(HostedApplication& hosted, DispatcherQueueController^ dispatcherQueueController)
    {
        try
        {
            if (hosted.manager != nullptr)
            {
                CloseObject(hosted.manager);
                hosted.manager = nullptr;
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

        hosted.application = nullptr;

        try
        {
            Application^ current = Application::Current;
            VERIFY_IS_NULL(current, L"Shutting Xaml down should release Application.Current.");
        }
        catch (...)
        {
        }
    }

    // Runs a scenario on a new STA thread that has a DispatcherQueueController and a new ApplicationCoverage_RecordingApp
    // as Application.Current, then tears that state down on the same thread, also when a verification in the scenario
    // failed (and threw).
    void RunWithRecordingApplicationOnNewThread(std::function<void(HostedApplication&)> scenario)
    {
        auto uiThread = RunOnNewThread([scenario]()
        {
            try
            {
                VERIFY_SUCCEEDED(::RoInitialize(RO_INIT_SINGLETHREADED));

                Application^ leftover = Application::Current;
                VERIFY_IS_NULL(leftover, L"No Application should exist before the test creates one.");

                DispatcherQueueController^ dispatcherQueueController = DispatcherQueueController::CreateOnCurrentThread();
                HostedApplication hosted;
                try
                {
                    hosted.application = ref new ApplicationCoverage_RecordingApp();
                    VERIFY_ARE_EQUAL(IdentityOf(hosted.application), IdentityOf(Application::Current),
                        L"The new Application should be Application.Current.");
                    scenario(hosted);
                }
                catch (Platform::Exception^ e)
                {
                    WEX::Logging::Log::Error(WEX::Common::String().Format(L"Unexpected exception 0x%08X", e->HResult));
                }
                catch (...)
                {
                    // A failed VERIFY has already logged its error.
                    LOG_OUTPUT(L"The scenario ended early.");
                }

                TearDownHostedApplication(hosted, dispatcherQueueController);
            }
            catch (Platform::Exception^ e)
            {
                // For example DispatcherQueueController::CreateOnCurrentThread failing before the scenario runs.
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

bool ApplicationCoverageHostingTests::TestSetup()
{
    WaitForDebugger();
    return true;
}

void ApplicationCoverageHostingTests::DerivedApplicationReceivesEachTypedActivationThroughOverrides()
{
    TestCleanupWrapper cleanup([]()
    {
        // TestServices is unavailable in Win32Explicit; the test's UI thread tears down its own Xaml state and
        // Application before it exits.
    });

    RunWithRecordingApplicationOnNewThread([](HostedApplication& hosted)
    {
        auto application = hosted.application;

        LOG_OUTPUT(L"Starting Xaml on the thread.");
        hosted.manager = WindowsXamlManager::InitializeForCurrentThread();
        VERIFY_ARE_EQUAL(1, application->CallCount(AppOverride::OnLaunched), L"Starting Xaml should launch the Application once.");
        VERIFY_ARE_EQUAL(IdentityOf(application), IdentityOf(Application::Current));

        auto view = ::Microsoft::WRL::Make<CoreApplicationViewDouble>();
        FrameworkViewOnCurrentThread frameworkView(view.Get());
        VERIFY_IS_TRUE(frameworkView.IsValid());
        VERIFY_ARE_EQUAL(S_OK, frameworkView.Initialize());

        struct ActivationCase
        {
            abi_activation::ActivationKind kind;
            const wchar_t* name;
            AppOverride expectedOverride;
        };

        // Protocol stands for every kind without a typed override: it reaches the generic OnActivated.
        const ActivationCase cases[] =
        {
            { abi_activation::ActivationKind_Launch, L"Launch", AppOverride::OnLaunched },
            { abi_activation::ActivationKind_Search, L"Search", AppOverride::OnSearchActivated },
            { abi_activation::ActivationKind_ShareTarget, L"ShareTarget", AppOverride::OnShareTargetActivated },
            { abi_activation::ActivationKind_File, L"File", AppOverride::OnFileActivated },
            { abi_activation::ActivationKind_FileOpenPicker, L"FileOpenPicker", AppOverride::OnFileOpenPickerActivated },
            { abi_activation::ActivationKind_FileSavePicker, L"FileSavePicker", AppOverride::OnFileSavePickerActivated },
            { abi_activation::ActivationKind_CachedFileUpdater, L"CachedFileUpdater", AppOverride::OnCachedFileUpdaterActivated },
            { abi_activation::ActivationKind_Protocol, L"Protocol", AppOverride::OnActivated },
        };

        for (const auto& activationCase : cases)
        {
            LOG_OUTPUT(L"Raising Activated with ActivationKind %s", activationCase.name);
            application->ResetRecords();
            const auto observation = RaiseActivated(view.Get(), activationCase.kind);

            VERIFY_ARE_EQUAL(S_OK, observation.invokeResult);
            for (size_t i = 0; i < static_cast<size_t>(AppOverride::Count); ++i)
            {
                const auto appOverride = static_cast<AppOverride>(i);
                WEX::Common::String message;
                message.Format(L"Calls of %s", GetAppOverrideName(appOverride));
                VERIFY_ARE_EQUAL((appOverride == activationCase.expectedOverride) ? 1 : 0, application->CallCount(appOverride), message);
            }
            VERIFY_ARE_EQUAL(observation.argsIdentity.Get(), application->LastArgsIdentity(activationCase.expectedOverride),
                L"The override should receive the activation args.");
            VERIFY_ARE_EQUAL(observation.argsReferencesBefore, observation.argsReferencesAfter, L"The activation should not keep the args.");

            if (activationCase.expectedOverride == AppOverride::OnLaunched)
            {
                Platform::String^ arguments = application->LastLaunchArguments();
                VERIFY_ARE_EQUAL(WEX::Common::String(c_launchArguments), WEX::Common::String(arguments != nullptr ? arguments->Data() : L"<null>"),
                    L"OnLaunched should receive the launch arguments.");
            }
        }

        VERIFY_ARE_EQUAL(IdentityOf(application), IdentityOf(Application::Current), L"Activations should not replace Application.Current.");

        VERIFY_ARE_EQUAL(S_OK, frameworkView.Uninitialize());
        VERIFY_ARE_EQUAL(1, view->RemoveActivatedCalls());
    });
}

void ApplicationCoverageHostingTests::DerivedApplicationResourceManagerRequestedAndPreCorePointerMode()
{
    TestCleanupWrapper cleanup([]()
    {
        // TestServices is unavailable in Win32Explicit; the test's UI thread tears down its own Xaml state and
        // Application before it exits.
    });

    RunWithRecordingApplicationOnNewThread([](HostedApplication& hosted)
    {
        using ::Microsoft::UI::Xaml::ApplicationRequiresPointerMode;
        using ::Microsoft::UI::Xaml::ResourceManagerRequestedEventArgs;
        using ResourceManagerRequestedHandler = ::Windows::Foundation::TypedEventHandler<Platform::Object^, ResourceManagerRequestedEventArgs^>;
        const HRESULT c_notSupported = static_cast<HRESULT>(0x80131515L);   // E_NOT_SUPPORTED

        auto application = hosted.application;

        LOG_OUTPUT(L"RequiresPointerMode before Xaml starts.");
        VERIFY_ARE_EQUAL(ApplicationRequiresPointerMode::Auto, application->RequiresPointerMode, L"A new Application should default to Auto.");
        application->RequiresPointerMode = ApplicationRequiresPointerMode::WhenRequested;
        VERIFY_ARE_EQUAL(ApplicationRequiresPointerMode::WhenRequested, application->RequiresPointerMode, L"The value should round-trip before Xaml starts.");

        struct ResourceManagerRequestRecord
        {
            int raised = 0;
            int raisedOnRemovedHandler = 0;
            int otherSender = 0;
            int nullArgs = 0;
            int customManagerSet = 0;
            HRESULT customManagerReadResult = S_OK;
        };
        auto record = std::make_shared<ResourceManagerRequestRecord>();
        IUnknown* const applicationIdentity = IdentityOf(application);

        const ::Windows::Foundation::EventRegistrationToken keptToken = application->ResourceManagerRequested += ref new ResourceManagerRequestedHandler(
            [record, applicationIdentity](Platform::Object^ sender, ResourceManagerRequestedEventArgs^ args)
            {
                try
                {
                    ++record->raised;
                    if (IdentityOf(sender) != applicationIdentity)
                    {
                        ++record->otherSender;
                    }
                    if (args == nullptr)
                    {
                        ++record->nullArgs;
                        return;
                    }

                    ComPtr<::ABI::Microsoft::UI::Xaml::IResourceManagerRequestedEventArgs> abiArgs;
                    HRESULT hr = reinterpret_cast<IInspectable*>(args)->QueryInterface(IID_PPV_ARGS(&abiArgs));
                    if (SUCCEEDED(hr))
                    {
                        ::ABI::Microsoft::Windows::ApplicationModel::Resources::IResourceManager* customManager = nullptr;
                        hr = abiArgs->get_CustomResourceManager(&customManager);
                        if (customManager != nullptr)
                        {
                            ++record->customManagerSet;
                            reinterpret_cast<IUnknown*>(customManager)->Release();
                        }
                    }
                    if (FAILED(hr))
                    {
                        record->customManagerReadResult = hr;
                    }
                }
                catch (...)
                {
                }
            });
        bool keptRegistered = true;
        auto removeKeptHandler = wil::scope_exit([application, keptToken, &keptRegistered]()
        {
            if (keptRegistered)
            {
                try
                {
                    application->ResourceManagerRequested -= keptToken;
                }
                catch (...)
                {
                }
            }
        });

        const ::Windows::Foundation::EventRegistrationToken removedToken = application->ResourceManagerRequested += ref new ResourceManagerRequestedHandler(
            [record](Platform::Object^, ResourceManagerRequestedEventArgs^)
            {
                ++record->raisedOnRemovedHandler;
            });
        application->ResourceManagerRequested -= removedToken;

        LOG_OUTPUT(L"Starting Xaml on the thread.");
        hosted.manager = WindowsXamlManager::InitializeForCurrentThread();
        LOG_OUTPUT(L"ResourceManagerRequested was raised %d time(s) during startup.", record->raised);

        // Starting Xaml creates the core's ResourceManager, which asks the Application for a custom one once.
        VERIFY_ARE_EQUAL(1, record->raised, L"Xaml should ask the Application for a ResourceManager once when it creates one.");
        VERIFY_ARE_EQUAL(0, record->otherSender, L"The sender should be the Application.");
        VERIFY_ARE_EQUAL(0, record->nullArgs, L"The args should not be null.");
        VERIFY_ARE_EQUAL(S_OK, record->customManagerReadResult);
        VERIFY_ARE_EQUAL(0, record->customManagerSet, L"The args should not carry a custom ResourceManager until a handler sets one.");
        VERIFY_ARE_EQUAL(0, record->raisedOnRemovedHandler, L"A removed handler should not be called.");

        application->ResourceManagerRequested -= keptToken;
        keptRegistered = false;

        // Starting Xaml loads the Application's markup (app.xaml), which makes RequiresPointerMode no longer settable.
        HRESULT setAfterStartResult = S_OK;
        try
        {
            application->RequiresPointerMode = ApplicationRequiresPointerMode::Auto;
        }
        catch (Platform::Exception^ e)
        {
            setAfterStartResult = e->HResult;
        }
        ClearRestrictedErrorInfo();
        LOG_OUTPUT(L"Setting RequiresPointerMode after Xaml started returned 0x%08X.", setAfterStartResult);
        VERIFY_ARE_EQUAL(c_notSupported, setAfterStartResult);
        VERIFY_ARE_EQUAL(ApplicationRequiresPointerMode::WhenRequested, application->RequiresPointerMode, L"A rejected set should not change the value.");
    });
}

void ApplicationCoverageHostingTests::DerivedApplicationFirstLaunchReceivesPlainLaunchArguments()
{
    TestCleanupWrapper cleanup([]()
    {
        // TestServices is unavailable in Win32Explicit; the test's UI thread tears down its own Xaml state and
        // Application before it exits.
    });

    RunWithRecordingApplicationOnNewThread([](HostedApplication& hosted)
    {
        auto application = hosted.application;
        application->RetainFirstLaunchArgs();

        LOG_OUTPUT(L"Starting Xaml on the thread; it launches the Application with its own launch args.");
        hosted.manager = WindowsXamlManager::InitializeForCurrentThread();
        VERIFY_ARE_EQUAL(1, application->CallCount(AppOverride::OnLaunched), L"Starting Xaml should launch the Application once.");

        auto launchArgs = application->FirstLaunchArgs();
        VERIFY_IS_NOT_NULL(launchArgs, L"OnLaunched should receive the UWP launch args.");

        VERIFY_ARE_EQUAL(::Windows::ApplicationModel::Activation::ActivationKind::Launch, launchArgs->Kind);
        VERIFY_ARE_EQUAL(::Windows::ApplicationModel::Activation::ApplicationExecutionState::NotRunning, launchArgs->PreviousExecutionState,
            L"A launch that starts Xaml is not a resume of a previous run.");
        VERIFY_IS_NULL(launchArgs->SplashScreen, L"Starting Xaml shows no splash screen.");
        VERIFY_IS_TRUE(launchArgs->TileId == nullptr || launchArgs->TileId->Length() == 0, L"The launch is not from a secondary tile.");
        VERIFY_IS_TRUE(launchArgs->Arguments == nullptr || launchArgs->Arguments->Length() == 0, L"The launch carries no arguments.");

        LOG_OUTPUT(L"The args are both an IActivatedEventArgs and an ILaunchActivatedEventArgs.");
        ::Microsoft::WRL::ComPtr<IInspectable> inspectable = reinterpret_cast<IInspectable*>(launchArgs);
        ::Microsoft::WRL::ComPtr<abi_activation::IActivatedEventArgs> activated;
        ::Microsoft::WRL::ComPtr<abi_activation::ILaunchActivatedEventArgs> launched;
        VERIFY_SUCCEEDED(inspectable.As(&activated));
        VERIFY_SUCCEEDED(inspectable.As(&launched));

        abi_activation::ActivationKind kind = abi_activation::ActivationKind_Protocol;
        abi_activation::ApplicationExecutionState state = abi_activation::ApplicationExecutionState_Running;
        VERIFY_SUCCEEDED(activated->get_Kind(&kind));
        VERIFY_SUCCEEDED(activated->get_PreviousExecutionState(&state));
        VERIFY_ARE_EQUAL(abi_activation::ActivationKind_Launch, kind);
        VERIFY_ARE_EQUAL(abi_activation::ApplicationExecutionState_NotRunning, state);

        ::Microsoft::WRL::ComPtr<abi_activation::ISplashScreen> splash;
        VERIFY_SUCCEEDED(activated->get_SplashScreen(&splash));
        VERIFY_IS_NULL(splash.Get());

        wrl::Wrappers::HString tileId;
        wrl::Wrappers::HString arguments;
        VERIFY_SUCCEEDED(launched->get_TileId(tileId.GetAddressOf()));
        VERIFY_SUCCEEDED(launched->get_Arguments(arguments.GetAddressOf()));
        VERIFY_ARE_EQUAL(0u, tileId.Length());
        VERIFY_ARE_EQUAL(0u, arguments.Length());

        ULONG iidCount = 0;
        IID* iids = nullptr;
        VERIFY_SUCCEEDED(inspectable->GetIids(&iidCount, &iids));
        bool reportsActivated = false;
        bool reportsLaunched = false;
        for (ULONG i = 0; i < iidCount; ++i)
        {
            reportsActivated = reportsActivated || IsEqualIID(iids[i], __uuidof(abi_activation::IActivatedEventArgs));
            reportsLaunched = reportsLaunched || IsEqualIID(iids[i], __uuidof(abi_activation::ILaunchActivatedEventArgs));
        }
        CoTaskMemFree(iids);
        VERIFY_IS_TRUE(reportsActivated, L"GetIids lists IActivatedEventArgs");
        VERIFY_IS_TRUE(reportsLaunched, L"GetIids lists ILaunchActivatedEventArgs");

        // IInspectable::GetRuntimeClassName must succeed on the args (the name itself is not part of any contract).
        wrl::Wrappers::HString runtimeClassName;
        VERIFY_SUCCEEDED(inspectable->GetRuntimeClassName(runtimeClassName.GetAddressOf()));
        LOG_OUTPUT(L"Runtime class name of the launch args: '%s'", runtimeClassName.GetRawBuffer(nullptr));

        ::Microsoft::WRL::ComPtr<IUnknown> unrelated;
        VERIFY_ARE_EQUAL(E_NOINTERFACE, inspectable->QueryInterface(__uuidof(abi_activation::IFileActivatedEventArgs), &unrelated),
            L"The plain launch args are not file activation args.");

        activated.Reset();
        launched.Reset();
        inspectable.Reset();
        launchArgs = nullptr;
        application->ReleaseFirstLaunchArgs();
    });
}

void ApplicationCoverageHostingTests::DerivedApplicationOnLaunchedFailureRaisesUnhandledException()
{
    TestCleanupWrapper cleanup([]()
    {
        // TestServices is unavailable in Win32Explicit; the test's UI thread tears down its own Xaml state and
        // Application before it exits.
    });

    RunWithRecordingApplicationOnNewThread([](HostedApplication& hosted)
    {
        auto application = hosted.application;

        struct UnhandledExceptionRecord
        {
            std::vector<HRESULT> reported;
        };
        auto record = std::make_shared<UnhandledExceptionRecord>();

        // Registered before anything can fail, and marks every error handled: an unhandled error would fail the
        // process fast.
        const ::Windows::Foundation::EventRegistrationToken unhandledToken = application->UnhandledException += ref new ::Microsoft::UI::Xaml::UnhandledExceptionEventHandler(
            [record](Platform::Object^, ::Microsoft::UI::Xaml::UnhandledExceptionEventArgs^ args)
            {
                try
                {
                    args->Handled = true;
                    record->reported.push_back(args->Exception.Value);
                }
                catch (...)
                {
                }
            });
        auto removeUnhandledHandler = wil::scope_exit([application, unhandledToken]()
        {
            try
            {
                application->UnhandledException -= unhandledToken;
            }
            catch (...)
            {
            }
        });

        LOG_OUTPUT(L"Starting Xaml on the thread.");
        hosted.manager = WindowsXamlManager::InitializeForCurrentThread();
        VERIFY_ARE_EQUAL(1, application->CallCount(AppOverride::OnLaunched), L"Starting Xaml should launch the Application once.");
        VERIFY_IS_TRUE(record->reported.empty(), L"A successful launch should not report an error.");

        auto view = ::Microsoft::WRL::Make<CoreApplicationViewDouble>();
        FrameworkViewOnCurrentThread frameworkView(view.Get());
        VERIFY_IS_TRUE(frameworkView.IsValid());
        VERIFY_ARE_EQUAL(S_OK, frameworkView.Initialize());

        LOG_OUTPUT(L"Raising a Launch activation whose OnLaunched throws.");
        application->ResetRecords();
        application->SetLaunchFailure(true);
        const auto failed = RaiseActivated(view.Get(), abi_activation::ActivationKind_Launch);
        application->SetLaunchFailure(false);
        DrainMessageQueue();

        LOG_OUTPUT(L"Activated returned 0x%08X; UnhandledException was raised %d time(s).",
            failed.invokeResult, static_cast<int>(record->reported.size()));
        for (const HRESULT reported : record->reported)
        {
            LOG_OUTPUT(L"  UnhandledException reported 0x%08X", reported);
        }

        VERIFY_ARE_EQUAL(E_ACCESSDENIED, failed.invokeResult, L"The activation should return the OnLaunched failure.");
        VERIFY_ARE_EQUAL(1, application->CallCount(AppOverride::OnLaunched));
        VERIFY_ARE_EQUAL(failed.argsIdentity.Get(), application->LastArgsIdentity(AppOverride::OnLaunched));
        VERIFY_ARE_EQUAL(failed.argsReferencesBefore, failed.argsReferencesAfter, L"The failed activation should release the args.");

        // FrameworkView reports the failure of the activation once, as the OnLaunched error, on the thread's own
        // Application.
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(record->reported.size()), L"UnhandledException should be raised once for the failed launch.");
        if (!record->reported.empty())
        {
            VERIFY_ARE_EQUAL(E_ACCESSDENIED, record->reported.front(), L"UnhandledException should report the OnLaunched failure.");
        }
        const size_t reportsAfterFailure = record->reported.size();

        LOG_OUTPUT(L"Raising a Launch activation that succeeds.");
        application->ResetRecords();
        const auto succeeded = RaiseActivated(view.Get(), abi_activation::ActivationKind_Launch);
        DrainMessageQueue();
        VERIFY_ARE_EQUAL(S_OK, succeeded.invokeResult);
        VERIFY_ARE_EQUAL(1, application->CallCount(AppOverride::OnLaunched));
        VERIFY_ARE_EQUAL(reportsAfterFailure, record->reported.size(), L"A successful launch should not report an error.");
        VERIFY_ARE_EQUAL(IdentityOf(application), IdentityOf(Application::Current), L"A failed launch should not replace Application.Current.");

        VERIFY_ARE_EQUAL(S_OK, frameworkView.Uninitialize());
        VERIFY_ARE_EQUAL(1, view->RemoveActivatedCalls());
    });
}

namespace
{
    enum class FocusManagerStaticEvent : size_t
    {
        GotFocus,
        LostFocus,
        GettingFocus,
        LosingFocus,
        FocusedElementRemoved,
        Count
    };

    struct StaticFocusHandlerRemovalResults
    {
        std::array<HRESULT, static_cast<size_t>(FocusManagerStaticEvent::Count)> removeResults;
        bool guardDestroyed = false;
        DWORD guardThreadId = 0;
        DWORD xamlThreadId = 0;
        bool guardAliveWhenScenarioEnded = false;

        StaticFocusHandlerRemovalResults()
        {
            removeResults.fill(E_PENDING);
        }
    };

    // Removes the FocusManager static focus handlers when it is destroyed. Only the GotFocus handler owns it, so it is
    // destroyed when Xaml releases that handler.
    struct StaticFocusHandlerRemovalGuard
    {
        ComPtr<::ABI::Microsoft::UI::Xaml::Input::IFocusManagerStatics> statics;
        ::Microsoft::UI::Xaml::Input::IFocusManagerStaticsPrivate^ staticsPrivate = nullptr;
        std::array<INT64, static_cast<size_t>(FocusManagerStaticEvent::Count)> tokens = {};
        std::shared_ptr<StaticFocusHandlerRemovalResults> results;

        ~StaticFocusHandlerRemovalGuard()
        {
            results->guardThreadId = ::GetCurrentThreadId();
            const auto remove = [this](FocusManagerStaticEvent kind, const std::function<HRESULT(::EventRegistrationToken)>& removeHandler)
            {
                ::EventRegistrationToken token = {};
                token.value = tokens[static_cast<size_t>(kind)];
                HRESULT hr = E_FAIL;
                try
                {
                    hr = removeHandler(token);
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                catch (...)
                {
                    hr = E_UNEXPECTED;
                }
                results->removeResults[static_cast<size_t>(kind)] = hr;
            };

            if (statics)
            {
                remove(FocusManagerStaticEvent::GotFocus, [this](::EventRegistrationToken token) { return statics->remove_GotFocus(token); });
                remove(FocusManagerStaticEvent::LostFocus, [this](::EventRegistrationToken token) { return statics->remove_LostFocus(token); });
                remove(FocusManagerStaticEvent::GettingFocus, [this](::EventRegistrationToken token) { return statics->remove_GettingFocus(token); });
                remove(FocusManagerStaticEvent::LosingFocus, [this](::EventRegistrationToken token) { return statics->remove_LosingFocus(token); });
            }
            if (staticsPrivate != nullptr)
            {
                remove(FocusManagerStaticEvent::FocusedElementRemoved, [this](::EventRegistrationToken token)
                {
                    ::Windows::Foundation::EventRegistrationToken cxToken;
                    cxToken.Value = token.value;
                    staticsPrivate->FocusedElementRemoved -= cxToken;
                    return S_OK;
                });
            }
            ClearRestrictedErrorInfo();

            statics.Reset();
            staticsPrivate = nullptr;
            results->guardDestroyed = true;
        }
    };
}

void ApplicationCoverageHostingTests::StaticFocusHandlersRemovedDuringXamlShutdown()
{
    TestCleanupWrapper cleanup([]()
    {
        // TestServices is unavailable in Win32Explicit; the test's UI thread tears down its own Xaml state and
        // Application before it exits.
    });

    auto results = std::make_shared<StaticFocusHandlerRemovalResults>();

    RunWithRecordingApplicationOnNewThread([results](HostedApplication& hosted)
    {
        using namespace ::Microsoft::UI::Xaml::Input;
        results->xamlThreadId = ::GetCurrentThreadId();

        LOG_OUTPUT(L"Starting Xaml on the thread.");
        hosted.manager = WindowsXamlManager::InitializeForCurrentThread();

        // The factory is taken before the shutdown, so removing the handlers during the shutdown activates nothing.
        Platform::Object^ factory = nullptr;
        VERIFY_SUCCEEDED(::Windows::Foundation::GetActivationFactory(wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Input.FocusManager").Get(),
            reinterpret_cast<IInspectable**>(&factory)));

        auto guard = std::make_shared<StaticFocusHandlerRemovalGuard>();
        guard->results = results;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(factory)->QueryInterface(IID_PPV_ARGS(&guard->statics)));
        guard->staticsPrivate = dynamic_cast<IFocusManagerStaticsPrivate^>(factory);
        VERIFY_IS_NOT_NULL(guard->staticsPrivate);

        std::weak_ptr<StaticFocusHandlerRemovalGuard> weakGuard = guard;
        auto& tokens = guard->tokens;
        tokens[static_cast<size_t>(FocusManagerStaticEvent::GotFocus)] = (FocusManager::GotFocus += ref new ::Windows::Foundation::EventHandler<FocusManagerGotFocusEventArgs^>(
            [guard](Platform::Object^, FocusManagerGotFocusEventArgs^) {})).Value;
        tokens[static_cast<size_t>(FocusManagerStaticEvent::LostFocus)] = (FocusManager::LostFocus += ref new ::Windows::Foundation::EventHandler<FocusManagerLostFocusEventArgs^>(
            [](Platform::Object^, FocusManagerLostFocusEventArgs^) {})).Value;
        tokens[static_cast<size_t>(FocusManagerStaticEvent::GettingFocus)] = (FocusManager::GettingFocus += ref new ::Windows::Foundation::EventHandler<GettingFocusEventArgs^>(
            [](Platform::Object^, GettingFocusEventArgs^) {})).Value;
        tokens[static_cast<size_t>(FocusManagerStaticEvent::LosingFocus)] = (FocusManager::LosingFocus += ref new ::Windows::Foundation::EventHandler<LosingFocusEventArgs^>(
            [](Platform::Object^, LosingFocusEventArgs^) {})).Value;
        tokens[static_cast<size_t>(FocusManagerStaticEvent::FocusedElementRemoved)] = (guard->staticsPrivate->FocusedElementRemoved += ref new FocusedElementRemovedEventHandler(
            [](Platform::Object^, Platform::Object^) {})).Value;

        // From now on, only the GotFocus handler (held by Xaml) owns the guard.
        guard = nullptr;
        factory = nullptr;
        results->guardAliveWhenScenarioEnded = !weakGuard.expired();
        LOG_OUTPUT(L"Static focus handlers registered; shutting Xaml down.");
    });

    LOG_OUTPUT(L"Removal guard destroyed: %d (alive when the scenario ended: %d), on the Xaml thread: %d",
        results->guardDestroyed, results->guardAliveWhenScenarioEnded, results->guardThreadId == results->xamlThreadId);
    for (size_t i = 0; i < results->removeResults.size(); ++i)
    {
        LOG_OUTPUT(L"Removing static focus handler %d during the shutdown returned 0x%08X", static_cast<int>(i), results->removeResults[i]);
    }

    // The handlers are released, and the guard destroyed, only when Xaml shuts down; removing every static focus handler
    // from that point succeeds.
    VERIFY_IS_TRUE(results->guardAliveWhenScenarioEnded);
    VERIFY_IS_TRUE(results->guardDestroyed);
    VERIFY_ARE_NOT_EQUAL(0ul, results->xamlThreadId);
    VERIFY_ARE_EQUAL(results->xamlThreadId, results->guardThreadId);
    for (const HRESULT hr : results->removeResults)
    {
        VERIFY_ARE_EQUAL(S_OK, hr);
    }
}

} // namespace Microsoft::UI::Xaml::Tests::Foundation::Hosting
