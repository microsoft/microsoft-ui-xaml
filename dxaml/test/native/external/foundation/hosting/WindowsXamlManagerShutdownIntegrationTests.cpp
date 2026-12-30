// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowsXamlManagerShutdownIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <ControlHelper.h>
#include <IslandCoreTestHelpers.h>
#include <Microsoft.UI.Xaml.h>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#pragma warning(disable:4698) // DispatcherQueueController::ShutdownQueue is marked experimental.

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

// An app-created Application, which the legacy shutdown model needs: the model is chosen from the Application before the
// thread's first WindowsXamlManager starts Xaml.
ref class WindowsXamlManagerShutdown_LegacyApp sealed : public Microsoft::UI::Xaml::Application
{
public:
    void OnLaunched(Microsoft::UI::Xaml::LaunchActivatedEventArgs^) override
    {
        ++m_launchCount;
    }

internal:
    int LaunchCount() { return m_launchCount; }

private:
    int m_launchCount = 0;
};

namespace
{
    using WindowsXamlManager = xaml_hosting::WindowsXamlManager;
    using ShutdownCompletedHandler = wf::TypedEventHandler<WindowsXamlManager^, xaml_hosting::XamlShutdownCompletedOnThreadEventArgs^>;

    struct UIThreadRun
    {
        bool finished = false;
        HRESULT roInitialize = E_PENDING; // the new thread's RoInitialize result (setup, not product behaviour)
    };

    // Runs the scenario on a new STA thread and reports whether it finished within 60 s and how the thread's
    // RoInitialize went (the scenario only runs when it succeeded). The scenario records its observations in state
    // it owns through a shared_ptr; the caller verifies them on the test thread.
    UIThreadRun RunOnNewUIThread(std::function<void()> scenario)
    {
        auto done = std::make_shared<Event>();
        auto roInitialize = std::make_shared<HRESULT>(E_PENDING);
        std::thread uiThread([scenario, done, roInitialize]()
        {
            auto signal = wil::scope_exit([done]() { done->Set(); });
            const HRESULT initialized = ::RoInitialize(RO_INIT_SINGLETHREADED);
            *roInitialize = initialized;
            try
            {
                if (SUCCEEDED(initialized))
                {
                    scenario();
                }
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"The UI thread scenario threw 0x%08X.", static_cast<unsigned int>(e->HResult));
            }
            catch (...)
            {
                LOG_OUTPUT(L"The UI thread scenario threw.");
            }
            if (SUCCEEDED(initialized))
            {
                ::RoUninitialize();
            }
        });
        UIThreadRun run;
        run.finished = done->WaitForNoThrow(std::chrono::milliseconds(60000));
        if (run.finished)
        {
            uiThread.join();
            run.roInitialize = *roInitialize;
        }
        else
        {
            uiThread.detach();
        }
        return run;
    }

    // Pumps this thread's messages (which runs its DispatcherQueue) until the condition holds or the timeout passes.
    bool PumpUntil(const std::function<bool()>& condition, ULONGLONG timeoutMs)
    {
        const ULONGLONG start = ::GetTickCount64();
        for (;;)
        {
            MSG msg = {};
            while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                ::TranslateMessage(&msg);
                ::DispatchMessageW(&msg);
            }
            if (condition())
            {
                return true;
            }
            if (::GetTickCount64() - start > timeoutMs)
            {
                return false;
            }
            ::MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
        }
    }

    // Runs everything this thread's DispatcherQueue already had queued at normal priority, then returns.
    bool PumpQueuedWork(msy::DispatcherQueueController^ dqc)
    {
        auto ran = std::make_shared<bool>(false);
        dqc->DispatcherQueue->TryEnqueue(ref new msy::DispatcherQueueHandler([ran]() { *ran = true; }));
        return PumpUntil([ran]() { return *ran; }, 10000);
    }

    HRESULT CloseManager(WindowsXamlManager^ manager)
    {
        Microsoft::WRL::ComPtr<ABI::Windows::Foundation::IClosable> closable;
        HRESULT hr = reinterpret_cast<IInspectable*>(manager)->QueryInterface(IID_PPV_ARGS(&closable));
        if (SUCCEEDED(hr))
        {
            hr = closable->Close();
        }
        return hr;
    }

    bool IsCurrentApplication(Platform::Object^ application)
    {
        return ControlHelper::AreSameObject(xaml::Application::Current, application);
    }

    WindowsXamlManagerShutdown_LegacyApp^ CreateLegacyModelApplication(bool* isVersion1)
    {
        auto application = ref new WindowsXamlManagerShutdown_LegacyApp();
        auto applicationPrivate = dynamic_cast<xaml::IFrameworkApplicationPrivate^>(application);
        *isVersion1 = false;
        if (applicationPrivate != nullptr)
        {
            applicationPrivate->ShutdownModel = xaml::ShutdownModel::Version1;
            *isVersion1 = applicationPrivate->ShutdownModel == xaml::ShutdownModel::Version1;
        }
        return application;
    }

}

bool WindowsXamlManagerShutdownIntegrationTests::ClassSetup()
{
    return true;
}

bool WindowsXamlManagerShutdownIntegrationTests::TestSetup()
{
    return true;
}

bool WindowsXamlManagerShutdownIntegrationTests::TestCleanup()
{
    return true;
}

void WindowsXamlManagerShutdownIntegrationTests::LegacyModelQueueShutdownClosesOpenManagers()
{
    // TestServices is unavailable in Win32Explicit; the scenario's UI thread shuts its own Xaml down.
    TestCleanupWrapper cleanup([]() {});

    struct Observations
    {
        bool noApplicationAtStart = false;
        bool isVersion1 = false;
        bool managersDistinct = false;
        bool noCurrentManagerWhileOpen = false;
        int launchCount = -1;
        bool parsedWhileOpen = false;
        bool applicationCurrentBeforeShutdown = false;
        bool applicationGoneAfterShutdown = false;
        bool noCurrentManagerAfterShutdown = false;
        HRESULT laterCloseA = E_PENDING;
        HRESULT laterCloseB = E_PENDING;
        int completedA = 0;
        int completedB = 0;
    };
    auto seen = std::make_shared<Observations>();

    const UIThreadRun run = RunOnNewUIThread([seen]()
    {
        seen->noApplicationAtStart = xaml::Application::Current == nullptr;
        auto dqc = msy::DispatcherQueueController::CreateOnCurrentThread();
        auto application = CreateLegacyModelApplication(&seen->isVersion1);

        WindowsXamlManager^ managerA = WindowsXamlManager::InitializeForCurrentThread();
        WindowsXamlManager^ managerB = WindowsXamlManager::InitializeForCurrentThread();
        seen->managersDistinct = !ControlHelper::AreSameObject(managerA, managerB);
        seen->noCurrentManagerWhileOpen = WindowsXamlManager::GetForCurrentThread() == nullptr;
        seen->launchCount = application->LaunchCount();

        managerA->XamlShutdownCompletedOnThread += ref new ShutdownCompletedHandler([seen](WindowsXamlManager^, xaml_hosting::XamlShutdownCompletedOnThreadEventArgs^) { ++seen->completedA; });
        managerB->XamlShutdownCompletedOnThread += ref new ShutdownCompletedHandler([seen](WindowsXamlManager^, xaml_hosting::XamlShutdownCompletedOnThreadEventArgs^) { ++seen->completedB; });

        {
            auto grid = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Width='37'/></Grid>"));
            seen->parsedWhileOpen = grid->Children->Size == 1 && safe_cast<xaml_controls::Button^>(grid->Children->GetAt(0))->Width == 37.0;
        }
        seen->applicationCurrentBeforeShutdown = IsCurrentApplication(application);

        // Both managers are still open: the legacy model closes them while the queue shuts down.
        dqc->ShutdownQueue();
        seen->applicationGoneAfterShutdown = xaml::Application::Current == nullptr;
        seen->noCurrentManagerAfterShutdown = WindowsXamlManager::GetForCurrentThread() == nullptr;

        if (seen->applicationGoneAfterShutdown)
        {
            seen->laterCloseA = CloseManager(managerA);
            seen->laterCloseB = CloseManager(managerB);
        }
        else
        {
            // Xaml was not shut down. No Close (explicit or from the destructor) may run on the shut-down queue, so the
            // managers are intentionally retained for the life of the process and the test thread reports the failure.
            static_cast<void>(new std::vector<WindowsXamlManager^>{ managerA, managerB });
        }
        managerA = nullptr;
        managerB = nullptr;
        application = nullptr;
    });

    VERIFY_IS_TRUE(run.finished, L"The UI thread finished.");
    VERIFY_SUCCEEDED(run.roInitialize, L"The scenario thread initialized the Windows Runtime (setup).");
    VERIFY_IS_TRUE(seen->noApplicationAtStart, L"No Application exists before the test creates one.");
    VERIFY_IS_TRUE(seen->isVersion1, L"The Application uses the legacy shutdown model.");
    VERIFY_IS_TRUE(seen->managersDistinct, L"Each InitializeForCurrentThread returns a new manager.");
    VERIFY_IS_TRUE(seen->noCurrentManagerWhileOpen, L"No manager is the thread's current one.");
    VERIFY_ARE_EQUAL(1, seen->launchCount, L"Only the first manager starts Xaml.");
    VERIFY_IS_TRUE(seen->parsedWhileOpen);
    VERIFY_IS_TRUE(seen->applicationCurrentBeforeShutdown);
    VERIFY_IS_TRUE(seen->applicationGoneAfterShutdown, L"Both managers closed and Xaml shut down before ShutdownQueue returned.");
    VERIFY_IS_TRUE(seen->noCurrentManagerAfterShutdown);
    VERIFY_ARE_EQUAL(S_OK, seen->laterCloseA);
    VERIFY_ARE_EQUAL(S_OK, seen->laterCloseB);
    VERIFY_ARE_EQUAL(0, seen->completedA, L"The legacy model does not raise XamlShutdownCompletedOnThread.");
    VERIFY_ARE_EQUAL(0, seen->completedB);
}

void WindowsXamlManagerShutdownIntegrationTests::LegacyModelReinitializeCancelsPendingClose()
{
    // TestServices is unavailable in Win32Explicit; the scenario's UI thread shuts its own Xaml down.
    TestCleanupWrapper cleanup([]() {});

    struct Observations
    {
        bool noApplicationAtStart = false;
        bool isVersion1 = false;
        HRESULT closeA = E_PENDING;
        bool applicationKeptRightAfterCloseA = false;
        bool managersDistinct = false;
        bool pendingWorkRan = false;
        bool applicationKeptAfterPendingWork = false;
        int launchCount = -1;
        bool parsedAfterPendingWork = false;
        HRESULT closeB = E_PENDING;
        bool applicationKeptRightAfterCloseB = false;
        bool applicationGoneAfterCloseB = false;
    };
    auto seen = std::make_shared<Observations>();

    const UIThreadRun run = RunOnNewUIThread([seen]()
    {
        seen->noApplicationAtStart = xaml::Application::Current == nullptr;
        auto dqc = msy::DispatcherQueueController::CreateOnCurrentThread();
        auto application = CreateLegacyModelApplication(&seen->isVersion1);

        WindowsXamlManager^ managerA = WindowsXamlManager::InitializeForCurrentThread();

        // Nothing pumps messages between closing the last manager and initializing the next one, so the queued
        // shutdown has not run yet.
        seen->closeA = CloseManager(managerA);
        seen->applicationKeptRightAfterCloseA = IsCurrentApplication(application);
        WindowsXamlManager^ managerB = WindowsXamlManager::InitializeForCurrentThread();
        seen->managersDistinct = !ControlHelper::AreSameObject(managerA, managerB);

        seen->pendingWorkRan = PumpQueuedWork(dqc);
        seen->applicationKeptAfterPendingWork = IsCurrentApplication(application);
        seen->launchCount = application->LaunchCount();
        if (seen->applicationKeptAfterPendingWork)
        {
            auto grid = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border Width='41'/></Grid>"));
            seen->parsedAfterPendingWork = grid->Children->Size == 1 && safe_cast<xaml_controls::Border^>(grid->Children->GetAt(0))->Width == 41.0;
        }

        seen->closeB = CloseManager(managerB);
        seen->applicationKeptRightAfterCloseB = IsCurrentApplication(application);
        seen->applicationGoneAfterCloseB = PumpUntil([]() { return xaml::Application::Current == nullptr; }, 10000);

        dqc->ShutdownQueue();
        managerA = nullptr;
        managerB = nullptr;
        application = nullptr;
    });

    VERIFY_IS_TRUE(run.finished, L"The UI thread finished.");
    VERIFY_SUCCEEDED(run.roInitialize, L"The scenario thread initialized the Windows Runtime (setup).");
    VERIFY_IS_TRUE(seen->noApplicationAtStart, L"No Application exists before the test creates one.");
    VERIFY_IS_TRUE(seen->isVersion1, L"The Application uses the legacy shutdown model.");
    VERIFY_ARE_EQUAL(S_OK, seen->closeA);
    VERIFY_IS_TRUE(seen->applicationKeptRightAfterCloseA, L"Closing the last manager shuts Xaml down asynchronously.");
    VERIFY_IS_TRUE(seen->managersDistinct);
    VERIFY_IS_TRUE(seen->pendingWorkRan, L"The queued work, including the pending shutdown, ran.");
    VERIFY_IS_TRUE(seen->applicationKeptAfterPendingWork, L"The new manager cancelled the pending shutdown.");
    VERIFY_ARE_EQUAL(1, seen->launchCount, L"Xaml was not started again.");
    VERIFY_IS_TRUE(seen->parsedAfterPendingWork, L"Xaml stays usable.");
    VERIFY_ARE_EQUAL(S_OK, seen->closeB);
    VERIFY_IS_TRUE(seen->applicationKeptRightAfterCloseB);
    VERIFY_IS_TRUE(seen->applicationGoneAfterCloseB, L"Closing the new manager shuts Xaml down.");
}

void WindowsXamlManagerShutdownIntegrationTests::RemovedShutdownCompletedHandlerIsNotRaised()
{
    // TestServices is unavailable in Win32Explicit; the scenario's UI thread shuts its own Xaml down.
    TestCleanupWrapper cleanup([]() {});

    struct Observations
    {
        bool isCurrentManager = false;
        HRESULT classNameResult = E_PENDING;
        std::wstring className;
        IslandCoreTestHelpers::IidReport iids;
        int removedHandlerCalls = 0;
        int keptHandlerCalls = 0;
        bool keptHandlerSenderIsManager = false;
        bool noCurrentManagerInKeptHandler = false;
        bool noCurrentManagerAfterShutdown = false;
    };
    auto seen = std::make_shared<Observations>();

    const UIThreadRun run = RunOnNewUIThread([seen]()
    {
        auto dqc = msy::DispatcherQueueController::CreateOnCurrentThread();
        WindowsXamlManager^ manager = WindowsXamlManager::InitializeForCurrentThread();
        seen->isCurrentManager = ControlHelper::AreSameObject(WindowsXamlManager::GetForCurrentThread(), manager);

        IUnknown* const managerIdentity = reinterpret_cast<IUnknown*>(manager);
        const wf::EventRegistrationToken removedToken = manager->XamlShutdownCompletedOnThread += ref new ShutdownCompletedHandler(
            [seen](WindowsXamlManager^, xaml_hosting::XamlShutdownCompletedOnThreadEventArgs^) { ++seen->removedHandlerCalls; });
        manager->XamlShutdownCompletedOnThread += ref new ShutdownCompletedHandler(
            [seen, managerIdentity](WindowsXamlManager^ sender, xaml_hosting::XamlShutdownCompletedOnThreadEventArgs^)
            {
                ++seen->keptHandlerCalls;
                seen->keptHandlerSenderIsManager = ControlHelper::AreSameObject(reinterpret_cast<IUnknown*>(sender), managerIdentity);
                seen->noCurrentManagerInKeptHandler = WindowsXamlManager::GetForCurrentThread() == nullptr;
            });
        manager->XamlShutdownCompletedOnThread -= removedToken;

        seen->classNameResult = IslandCoreTestHelpers::ReadRuntimeClassName(reinterpret_cast<IInspectable*>(manager), &seen->className);
        seen->iids = IslandCoreTestHelpers::ReadIids(reinterpret_cast<IInspectable*>(manager));

        dqc->ShutdownQueue();
        seen->noCurrentManagerAfterShutdown = WindowsXamlManager::GetForCurrentThread() == nullptr;
        manager = nullptr;
    });

    VERIFY_IS_TRUE(run.finished, L"The UI thread finished.");
    VERIFY_SUCCEEDED(run.roInitialize, L"The scenario thread initialized the Windows Runtime (setup).");
    const auto& iids = seen->iids;
    LOG_OUTPUT(L"Runtime class '%s', %u IIDs (%d failed QueryInterface)", seen->className.c_str(), static_cast<unsigned>(iids.iids.size()), iids.failedQIs);
    VERIFY_IS_TRUE(seen->isCurrentManager);
    VERIFY_ARE_EQUAL(S_OK, seen->classNameResult);
    VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Hosting.WindowsXamlManager"), seen->className);
    VERIFY_ARE_EQUAL(S_OK, iids.hr);
    VERIFY_IS_TRUE(iids.Contains(__uuidof(ABI::Microsoft::UI::Xaml::Hosting::IWindowsXamlManager)));
    VERIFY_IS_TRUE(iids.Contains(__uuidof(ABI::Microsoft::UI::Xaml::Hosting::IWindowsXamlManager2)));
    VERIFY_IS_TRUE(iids.Contains(__uuidof(ABI::Windows::Foundation::IClosable)));
    VERIFY_ARE_EQUAL(0, iids.failedQIs, L"The manager answers every interface it lists.");
    VERIFY_ARE_EQUAL(0, seen->removedHandlerCalls, L"The removed handler is not called.");
    VERIFY_ARE_EQUAL(1, seen->keptHandlerCalls, L"The remaining handler is called once.");
    VERIFY_IS_TRUE(seen->keptHandlerSenderIsManager);
    VERIFY_IS_TRUE(seen->noCurrentManagerInKeptHandler, L"The thread's manager is gone when the event is raised.");
    VERIFY_IS_TRUE(seen->noCurrentManagerAfterShutdown);
}

#if WI_IS_FEATURE_PRESENT(Feature_ExperimentalApi)
void WindowsXamlManagerShutdownIntegrationTests::VerifyPendingLoadedIsSkippedButUnloadedRunsDuringXamlShutdown()
{
    TestCleanupWrapper cleanup([]() {});

    struct Observations
    {
        HRESULT failure = S_OK;
        int loadedCount = 0;
        int unloadedCount = 0;
        bool rootLoaded = false;
        bool wasAttached = false;
        bool wasDetachedDuringCleanup = false;
        bool noCurrentManagerAfterShutdown = false;
    };
    auto seen = std::make_shared<Observations>();

    const UIThreadRun run = RunOnNewUIThread([seen]()
    {
        try
        {
            VERIFY_IS_TRUE(Microsoft::UI::Xaml::Settings::XamlOptionalChanges::EnableChange(
                Microsoft::UI::Xaml::Settings::XamlChangeId::ControlsUseLoaded2), L"Enable the lifecycle contract before XAML initialization.");
            auto dqc = msy::DispatcherQueueController::CreateOnCurrentThread();
            auto rootHolder = std::make_shared<xaml_controls::Grid^>(nullptr);
            // Register before XAML so its shutdown callback closes the tree immediately after we queue Loaded.
            dqc->DispatcherQueue->FrameworkShutdownStarting += ref new wf::TypedEventHandler<msy::DispatcherQueue^, msy::DispatcherQueueShutdownStartingEventArgs^>(
                [seen, rootHolder](msy::DispatcherQueue^, msy::DispatcherQueueShutdownStartingEventArgs^)
                {
                    auto child = ref new xaml_controls::Border();
                    child->Loaded += ref new xaml::RoutedEventHandler([seen](Platform::Object^, xaml::RoutedEventArgs^) { ++seen->loadedCount; });
                    child->Unloaded += ref new xaml::RoutedEventHandler([seen](Platform::Object^ sender, xaml::RoutedEventArgs^)
                    {
                        ++seen->unloadedCount;
                        seen->wasDetachedDuringCleanup = !safe_cast<xaml_controls::Border^>(sender)->IsLoaded;
                    });
                    (*rootHolder)->Children->Append(child);
                    seen->wasAttached = child->IsLoaded;
                });

            WindowsXamlManager^ manager = WindowsXamlManager::InitializeForCurrentThread();
            auto root = ref new xaml_controls::Grid();
            *rootHolder = root;
            root->Loaded += ref new xaml::RoutedEventHandler([seen, dqc](Platform::Object^, xaml::RoutedEventArgs^)
            {
                seen->rootLoaded = true;
                dqc->DispatcherQueue->EnqueueEventLoopExit();
            });
            auto window = ref new xaml::Window();
            window->Content = root;
            window->Activate();
            dqc->DispatcherQueue->RunEventLoop();

            dqc->ShutdownQueue();
            seen->noCurrentManagerAfterShutdown = WindowsXamlManager::GetForCurrentThread() == nullptr;
            *rootHolder = nullptr;
            window = nullptr;
            root = nullptr;
            manager = nullptr;
        }
        catch (Platform::Exception^ e)
        {
            seen->failure = e->HResult;
        }
    });

    VERIFY_IS_TRUE(run.finished, L"The UI thread shuts down while the test thread remains alive.");
    VERIFY_SUCCEEDED(run.roInitialize, L"The scenario thread initialized the Windows Runtime (setup).");
    VERIFY_SUCCEEDED(seen->failure, L"The UI thread scenario must not fail.");
    VERIFY_IS_TRUE(seen->rootLoaded, L"The root loaded before shutdown.");
    VERIFY_IS_TRUE(seen->wasAttached, L"The child entered the live tree before shutdown.");
    VERIFY_ARE_EQUAL(0, seen->loadedCount, L"Shutdown must not deliver the child's pending Loaded event.");
    VERIFY_ARE_EQUAL(1, seen->unloadedCount, L"Shutdown must deliver Unloaded cleanup exactly once.");
    VERIFY_IS_TRUE(seen->wasDetachedDuringCleanup, L"The child has left the live tree before cleanup runs.");
    VERIFY_IS_TRUE(seen->noCurrentManagerAfterShutdown, L"XAML has shut down on the scenario thread.");
}
#endif

} } } } } }