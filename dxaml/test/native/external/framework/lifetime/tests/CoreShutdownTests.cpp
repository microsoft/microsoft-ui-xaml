// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CoreShutdownTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <wil/result_macros.h>
#include <SafeEventRegistration.h>
#include <TestEvent.h>
#include <wrl.h>
#include <Microsoft.UI.Xaml.h>
#include <Microsoft.UI.Xaml.hosting.referencetracker.h>
#include <HostingCoverageXamlTestHooks.h>
#include "..\..\FrameworkTestHelpers.h"
#if defined(MUX_TIP_REAL)
#define wil_details_GetKernelBaseModuleHandle() GetModuleHandleW(L"kernelbase.dll")
#include <tip/tip.h>
#undef wil_details_GetKernelBaseModuleHandle
#endif

using namespace Platform;
using namespace ::Windows::Foundation;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace WEX::Logging;
using namespace WEX::Common;
using namespace Microsoft;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Lifetime {

bool CoreShutdownTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool CoreShutdownTests::TestSetup()
{
    return true;
}

bool CoreShutdownTests::TestCleanup()
{
    // Deliberately don't shut down core in test cleanup, because the tests manually do this themselves.
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void CoreShutdownTests::OffThreadReleaseBeforeIslandCreation()
{
    TestServices::WindowHelper->InitializeXaml();
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    xaml::RoutedEventArgs^ args = nullptr;
    RunOnUIThread([&]
    {
        VERIFY_IS_NULL(TestServices::WindowHelper->WindowContent);
        args = ref new xaml::RoutedEventArgs();
    });

    // Releasing off the UI thread queues cleanup, but there is no XAML island to tick build-tree work.
    args = nullptr;
    TestServices::WindowHelper->WaitForIdle();
}

void CoreShutdownTests::OffThreadReleaseWakesIdleCleanup()
{
    struct ReleaseState
    {
        Event destroyed;
        DWORD threadId = 0;
    };
    class ReleaseSignal final : public WRL::RuntimeClass<IInspectable>
    {
        InspectableClass(L"LifetimeTests.ReleaseSignal", BaseTrust);
    public:
        explicit ReleaseSignal(std::shared_ptr<ReleaseState> state) : m_state(std::move(state)) {}
        ~ReleaseSignal()
        {
            m_state->threadId = GetCurrentThreadId();
            m_state->destroyed.Set();
        }
    private:
        std::shared_ptr<ReleaseState> m_state;
    };

    TestServices::WindowHelper->InitializeXaml();
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });
    auto state = std::make_shared<ReleaseState>();
    DWORD uiThreadId = 0;
    xaml_controls::Grid^ element = nullptr;
    RunOnUIThread([&]
    {
        uiThreadId = GetCurrentThreadId();
        TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        element = ref new xaml_controls::Grid();
        auto signal = WRL::Make<ReleaseSignal>(state);
        VERIFY_IS_NOT_NULL(signal.Get());
        element->Tag = reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(signal.Get()));
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_IS_FALSE(state->destroyed.HasFired());
    VERIFY_ARE_NOT_EQUAL(uiThreadId, GetCurrentThreadId());

    // Only a passive native destructor notification is observed after the off-thread release.
    // No GC, WaitForIdle, rendering request, or queue enumeration may help the cleanup wake.
    element = nullptr;
    const bool destroyed = state->destroyed.WaitForNoThrow(std::chrono::seconds(5));
    VERIFY_IS_TRUE(destroyed);
    if (destroyed)
    {
        VERIFY_ARE_EQUAL(uiThreadId, state->threadId);
    }
}

void CoreShutdownTests::CleanupTipCompletesAcrossTicks()
{
#if !defined(MUX_TIP_REAL)
    Log::Result(TestResults::Skipped, L"The public TiP stub has no running tests to observe.");
#else
    // Older Windows builds lack the TiP exports, so the product never starts a sample there.
    if (!GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "TestCreate"))
    {
        Log::Result(TestResults::Skipped, L"TiP is not available on this OS.");
        return;
    }

    struct ReleaseState
    {
        Event destroyed;
        DWORD delayMs = 0;
    };
    class ReleaseSignal final : public WRL::RuntimeClass<IInspectable>
    {
        InspectableClass(L"LifetimeTests.TipReleaseSignal", BaseTrust);
    public:
        explicit ReleaseSignal(std::shared_ptr<ReleaseState> state) : m_state(std::move(state)) {}
        ~ReleaseSignal()
        {
            m_state->destroyed.Set();
            Sleep(m_state->delayMs);
        }
    private:
        std::shared_ptr<ReleaseState> m_state;
    };
    // UIAffinityReleaseQueueCleanupTest is process-scoped, so its running sample can be opened by measure id.
    constexpr unsigned int cleanupMeasure = 64884230;

    TestServices::WindowHelper->InitializeXaml();
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });
    std::shared_ptr<ReleaseState> states[3];
    xaml_controls::Grid^ elements[3] = {};
    // The first release outlasts the 40 ms cleanup budget, so the drain spans ticks.
    RunOnUIThread([&]
    {
        TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid();
        for (int i = 0; i < 3; ++i)
        {
            states[i] = std::make_shared<ReleaseState>();
            elements[i] = ref new xaml_controls::Grid();
            auto signal = WRL::Make<ReleaseSignal>(states[i]);
            elements[i]->Tag = reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(signal.Get()));
        }
        states[0]->delayMs = 60;
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_IS_FALSE(static_cast<bool>(tip::open_dynamic(cleanupMeasure)));

    elements[0] = nullptr;
    elements[1] = nullptr;
    VERIFY_IS_TRUE(states[0]->destroyed.WaitForNoThrow(std::chrono::seconds(5)));
    // The first pass is still releasing, so its sample is running.
    GUID sampleId{};
    {
        auto running = tip::open_dynamic(cleanupMeasure);
        VERIFY_IS_TRUE(static_cast<bool>(running));
        sampleId = running.test_id();
    }
    // Arrives before the queue drains, so it joins the running sample.
    elements[2] = nullptr;
    VERIFY_IS_TRUE(states[1]->destroyed.WaitForNoThrow(std::chrono::seconds(5)));
    VERIFY_IS_TRUE(states[2]->destroyed.WaitForNoThrow(std::chrono::seconds(5)));
    TestServices::WindowHelper->WaitForIdle();

    // The drain completed the sample and left none running.
    VERIFY_IS_FALSE(static_cast<bool>(tip::open_dynamic(sampleId, cleanupMeasure)));
    VERIFY_IS_FALSE(static_cast<bool>(tip::open_dynamic(cleanupMeasure)));
#endif
}

// Exposed an edge case in our peer cleanup
// When the core is shutdown, we walk all the DOs, and disconnect the framework peers from the core
// objects, which gives the core objects a chance to tear down with an intact core.
// EventArgs are somewhat special because they aren't DOs, but they still have a core CEventArgs object
// to tear down. RoutedEventArgs are even more special because they keep a ref on a CDependencyObject (the event source)
// so their teardown may involve releasing the final ref on a CDependencyObject, so we need to be sure to perform this
// as well when we shutdown the core.
//
// The crash dumps typically manifest as memory corruption in the finalizer thread, running after the core is gone.
// This test attempts to deterministically simulate that situation by deliberately getting a RoutedEventArgs object to outlive the core
void CoreShutdownTests::RoutedEventArgsCleanup()
{
    TestServices::WindowHelper->InitializeXaml();

    xaml::SizeChangedEventArgs^ preservedArgs = nullptr;
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    {
        auto eventRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, SizeChanged);
        auto eventWrapper = std::make_shared<Event>();
        xaml_shapes::Rectangle^ source = nullptr;

        RunOnUIThread([&]
        {
            source = ref new xaml_shapes::Rectangle();
            source->Width = 100;
            source->Height = 100;

            eventRegistration.Attach(
                source,
                ref new xaml::SizeChangedEventHandler(
                    [&](Platform::Object^, xaml::SizeChangedEventArgs^ args)
            {
                eventWrapper->Set();
                preservedArgs = args;
            }));

            TestServices::WindowHelper->WindowContent = source;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            source->Width = 200;
        });
        TestServices::WindowHelper->WaitForIdle();

        eventWrapper->WaitForDefault();
        VERIFY_IS_TRUE(eventWrapper->HasFired());
        VERIFY_IS_NOT_NULL(preservedArgs);

        // Clear the tree
        RunOnUIThread([&]
        {
            source = nullptr;
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Shutdown Xaml. This causes the core to shutdown all the DOs and other objects needing shutdown
        // logic. This should release the core CEventArgs from the peer
        shutdownGuard.reset();
    }

    // Kill the args. deliberately off-thread
    preservedArgs = nullptr;
}

// Regression test for the shutdown access violation in CInputServices::GetPrimaryRegisteredIslandInputSite.
//
// A TextBox that still has focus when the core is torn down is kept alive by the text core rather than
// by the visual tree, so it outlives ResetCoreWindowVisualTree and is destroyed by CCoreServices::~CCoreServices
// at "delete m_pTextCore". That teardown synchronously re-enters input:
//   CTextBoxBase::Destroy -> OnTxInPlaceDeactivate -> ShowGrippers -> TxGetWindow
//     -> CDependencyObject::GetElementIslandInputSite -> CInputServices::GetPrimaryRegisteredIslandInputSite
// m_inputServices is an xref_ptr, so resetting it before the text core is deleted destroys CInputServices
// and that callback then runs on a null instance, faulting while reading m_islandInputSiteRegistrations.
//
// The test deliberately leaves the focused TextBox in the tree across shutdown. It fails as an access
// violation (0xC0000005) if the reset is ordered before the text core teardown.
void CoreShutdownTests::FocusedTextBoxAtCoreShutdown()
{
    TestServices::WindowHelper->InitializeXaml();

    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    xaml_controls::TextBox^ textBox = nullptr;

    RunOnUIThread([&]
    {
        textBox = ref new xaml_controls::TextBox();
        textBox->Text = L"focused text input at shutdown";
        textBox->ContextFlyout = nullptr;
        textBox->SelectionFlyout = nullptr;
        TestServices::WindowHelper->WindowContent = textBox;
    });
    TestServices::WindowHelper->WaitForIdle();

    // Focus activates the RichEdit host in place, which is what arms the deactivation callback below.
    RunOnUIThread([&]
    {
        VERIFY_IS_TRUE(textBox->Focus(xaml::FocusState::Programmatic));
    });
    TestServices::WindowHelper->WaitForIdle();

    // Release the test's reference but deliberately leave the TextBox focused and in the tree, so the
    // text core owns the final reference and drops it during core destruction.
    RunOnUIThread([&]
    {
        textBox = nullptr;
    });

    shutdownGuard.reset();
}

void CoreShutdownTests::PageOffThreadReleaseAfterCoreShutdown()
{
    TestServices::WindowHelper->InitializeXaml();

    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    DWORD uiThreadId = 0;
    xaml_controls::Page^ preservedPage = nullptr;

    RunOnUIThread([&]
    {
        uiThreadId = GetCurrentThreadId();
        preservedPage = ref new xaml_controls::Page();
        preservedPage->Content = ref new xaml_controls::Grid();
        TestServices::WindowHelper->WindowContent = preservedPage;
    });
    TestServices::WindowHelper->WaitForIdle();

    VERIFY_ARE_NOT_EQUAL(uiThreadId, GetCurrentThreadId());

    // Leave preservedPage in the live tree across core shutdown so Page::ArrangeOverride registers
    // its layout-bounds callback and the test thread drops the final Page reference after teardown.
    shutdownGuard.reset();

    // Release the last Page reference off-thread after DXamlCore teardown.
    preservedPage = nullptr;
}

// A DependencyObject that the app keeps past XAML shutdown is disconnected from the core during shutdown. Its
// agile Dispatcher and DispatcherQueue properties stay readable from any thread and then report no dispatcher.
void CoreShutdownTests::DisconnectedDependencyObjectHasNoDispatcher()
{
    TestServices::WindowHelper->InitializeXaml();

    xaml_controls::Grid^ preservedElement = nullptr;
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    bool hadDispatcherQueue = false;
    bool isUIThreadQueue = false;
    {
        // The cleanup wrapper must finish before the manual shutdown below, so it lives in this scope.
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]
        {
            preservedElement = ref new xaml_controls::Grid();
            auto queue = preservedElement->DispatcherQueue;
            auto currentQueue = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
            hadDispatcherQueue = (queue != nullptr);
            if (queue != nullptr && currentQueue != nullptr)
            {
                isUIThreadQueue = Helpers::AreSameObject(queue, currentQueue);
            }
            LOG_OUTPUT(L"Before shutdown: DispatcherQueue %s, Dispatcher %s.",
                hadDispatcherQueue ? L"set" : L"null", preservedElement->Dispatcher != nullptr ? L"set" : L"null");
        });
        TestServices::WindowHelper->WaitForIdle();
    }
    VERIFY_IS_TRUE(hadDispatcherQueue, L"A live element reports a DispatcherQueue.");
    VERIFY_IS_TRUE(isUIThreadQueue, L"The element's DispatcherQueue is the UI thread's queue.");

    // Shut down XAML while the test still holds the element. Shutdown disconnects every peer from its core object.
    shutdownGuard.reset();

    LOG_OUTPUT(L"After shutdown the preserved element reports no Dispatcher and no DispatcherQueue.");
    HRESULT readResult = S_OK;
    bool dispatcherIsNull = false;
    bool dispatcherQueueIsNull = false;
    try
    {
        dispatcherIsNull = (preservedElement->Dispatcher == nullptr);
        dispatcherQueueIsNull = (preservedElement->DispatcherQueue == nullptr);
    }
    catch (Platform::Exception^ e)
    {
        readResult = e->HResult;
    }
    LOG_OUTPUT(L"Reading the dispatchers returned 0x%08x.", static_cast<unsigned int>(readResult));
    VERIFY_ARE_EQUAL(S_OK, readResult);
    VERIFY_IS_TRUE(dispatcherIsNull);
    VERIFY_IS_TRUE(dispatcherQueueIsNull);

    // Release the element deliberately off the UI thread, after the core is gone.
    preservedElement = nullptr;
}

// An app can keep a window's XamlRoot after XAML shut down on that thread and release it later from another thread,
// usually the finalizer. The content root behind the XamlRoot can only be torn down on its thread while the core
// runs, so XAML releases it there during shutdown, and the late release frees only the XamlRoot.
void CoreShutdownTests::XamlRootReleasedOffThreadAfterCoreShutdown()
{
    TestServices::WindowHelper->InitializeXaml();

    xaml::XamlRoot^ preservedXamlRoot = nullptr;
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    {
        // The cleanup wrapper must finish before the manual shutdown below, so it lives in this scope.
        TestCleanupWrapper cleanup;

        // A page's bottom app bar makes the XamlRoot create its app bar service and layout bounds helper, and showing
        // a dialog creates its dialog list. XAML releases all of them with the content root during shutdown.
        xaml_controls::Page^ content = nullptr;
        xaml_controls::ContentDialog^ dialog = nullptr;
        RunOnUIThread([&]
        {
            content = ref new xaml_controls::Page();
            content->BottomAppBar = ref new xaml_controls::CommandBar();
            TestServices::WindowHelper->WindowContent = content;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();
        RunOnUIThread([&]
        {
            dialog = ref new xaml_controls::ContentDialog();
            dialog->CloseButtonText = L"Close";
            dialog->XamlRoot = content->XamlRoot;
            openedRegistration.Attach(dialog,
                ref new TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogOpenedEventArgs^>(
                    [openedEvent](xaml_controls::ContentDialog^, xaml_controls::ContentDialogOpenedEventArgs^)
            {
                openedEvent->Set();
            }));
            closedRegistration.Attach(dialog,
                ref new TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosedEventArgs^>(
                    [closedEvent](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosedEventArgs^)
            {
                closedEvent->Set();
            }));
            dialog->ShowAsync();
        });
        openedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&] { dialog->Hide(); });
        closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]
        {
            preservedXamlRoot = content->XamlRoot;
            dialog = nullptr;
            content = nullptr;
        });
    }
    VERIFY_IS_NOT_NULL(preservedXamlRoot, L"The window's content has a XamlRoot.");

    // Shut down XAML while the test still holds the XamlRoot.
    shutdownGuard.reset();

    LOG_OUTPUT(L"Releasing the XamlRoot on the test thread after XAML shut down.");
    preservedXamlRoot = nullptr;
}

// An app can keep a ListView, ComboBox or other Selector past XAML shutdown and release it later from another thread,
// usually the finalizer. The Selector is then destroyed off its UI thread, where it can't remove the handler on its own
// FocusEngaged event; it skips that, because the handler goes away with the Selector.
void CoreShutdownTests::SelectorReleasedOffThreadAfterCoreShutdown()
{
    TestServices::WindowHelper->InitializeXaml();

    xaml_controls::ListView^ preservedListView = nullptr;
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    {
        // The cleanup wrapper must finish before the manual shutdown below, so it lives in this scope.
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]
        {
            preservedListView = ref new xaml_controls::ListView();
        });
        TestServices::WindowHelper->WaitForIdle();
    }
    VERIFY_IS_NOT_NULL(preservedListView);

    // Shut down XAML while the test still holds the ListView.
    shutdownGuard.reset();

    LOG_OUTPUT(L"Releasing the ListView on the test thread after XAML shut down.");
    preservedListView = nullptr;
}

// An object that outlives XAML shutdown is destroyed on another thread, usually the finalizer. Objects built on a
// DependencyObject, such as the controls library's, release what they hold through its tracker handles (for
// example their event handlers), so once the core is gone those calls must work from that thread.
void CoreShutdownTests::TrackerHandlesWorkOffThreadAfterCoreShutdown()
{
    class TrackedValue final : public WRL::RuntimeClass<IInspectable>
    {
        InspectableClass(L"LifetimeTests.TrackedValue", BaseTrust);
    };

    TestServices::WindowHelper->InitializeXaml();

    xaml_controls::Grid^ preservedElement = nullptr;
    WRL::ComPtr<::ITrackerOwner> owner;
    ::TrackerHandle handle = nullptr;
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    auto value = WRL::Make<TrackedValue>();
    VERIFY_IS_NOT_NULL(value.Get());
    WRL::ComPtr<IUnknown> expected;
    VERIFY_SUCCEEDED(value.As(&expected));

    HRESULT qi = E_FAIL;
    HRESULT create = E_FAIL;
    HRESULT set = E_FAIL;
    {
        // The cleanup wrapper must finish before the manual shutdown below, so it lives in this scope.
        TestCleanupWrapper cleanup;
        RunOnUIThread([&]
        {
            preservedElement = ref new xaml_controls::Grid();
            qi = reinterpret_cast<IUnknown*>(preservedElement)->QueryInterface(IID_PPV_ARGS(&owner));
            if (SUCCEEDED(qi))
            {
                create = owner->CreateTrackerHandle(&handle);
                if (SUCCEEDED(create))
                {
                    set = owner->SetTrackerValue(handle, expected.Get());
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();
    }
    VERIFY_ARE_EQUAL(S_OK, qi);
    VERIFY_ARE_EQUAL(S_OK, create);
    VERIFY_ARE_EQUAL(S_OK, set);

    WRL::ComPtr<IUnknown> read;
    VERIFY_IS_FALSE(owner->TryGetSafeTrackerValue(handle, &read), L"While XAML runs, the test thread is rejected.");

    shutdownGuard.reset();

    LOG_OUTPUT(L"After shutdown the test thread can use the preserved element's tracker handles.");
    VERIFY_IS_TRUE(owner->TryGetSafeTrackerValue(handle, &read));
    WRL::ComPtr<IUnknown> readIdentity;
    if (read)
    {
        VERIFY_SUCCEEDED(read.As(&readIdentity));
    }
    VERIFY_ARE_EQUAL(expected.Get(), readIdentity.Get());

    ::TrackerHandle secondHandle = nullptr;
    VERIFY_ARE_EQUAL(S_OK, owner->CreateTrackerHandle(&secondHandle));
    VERIFY_ARE_EQUAL(S_OK, owner->SetTrackerValue(secondHandle, expected.Get()));
    VERIFY_ARE_EQUAL(S_OK, owner->DeleteTrackerHandle(secondHandle));

    VERIFY_ARE_EQUAL(S_OK, owner->SetTrackerValue(handle, nullptr));
    VERIFY_ARE_EQUAL(S_OK, owner->DeleteTrackerHandle(handle));

    // Release the element deliberately off the UI thread, after the core is gone.
    owner = nullptr;
    preservedElement = nullptr;
}

void CoreShutdownTests::EventSourceRevokeDuringPeerTeardown()
{
    struct TeardownRevokeCounts
    {
        bool revoked = false;
        HRESULT removeHr = E_FAIL;
        HRESULT reentrantAddHr = E_FAIL;
        UINT32 addsBeforeRevoke = 0;
        UINT32 removesBeforeRevoke = 0;
        UINT32 addsAfterRemove = 0;
        UINT32 removesAfterRemove = 0;
        UINT32 addsAfterReentrantAdd = 0;
        UINT32 removesAfterReentrantAdd = 0;
    };

    class TeardownEventRevoker final : public WRL::RuntimeClass<IInspectable>
    {
        InspectableClass(L"LifetimeTests.TeardownEventRevoker", BaseTrust);
    public:
        explicit TeardownEventRevoker(std::function<void()> onTeardown)
            : m_onTeardown(std::move(onTeardown))
        {
        }

        ~TeardownEventRevoker()
        {
            // Runs synchronously inside DependencyObject::DisconnectFrameworkPeerCore -> ClearPeerReferences
            // after all event sources have already called Disconnect() and while m_pDO is still non-null.
            if (m_onTeardown)
            {
                m_onTeardown();
            }
        }

    private:
        std::function<void()> m_onTeardown;
    };

    TestServices::WindowHelper->InitializeXaml();
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });
    auto themeResetGuard = wil::scope_exit([]
    {
        try
        {
            RunOnUIThread([]
            {
                TestServices::ThemingHelper->UnsetApplicationRequestedTheme();
            });
            TestServices::WindowHelper->WaitForIdle();
        }
        catch (...)
        {
        }
    });

    auto verifySingleEventTeardown = [](
        const wchar_t* label,
        const std::function<std::function<void()>(
            xaml_controls::Border^,
            HostingCoverageXamlTestHooks::IXamlTestHooks*,
            const std::shared_ptr<TeardownRevokeCounts>&)>& attachAndBuildRevokeAction)
    {
        auto state = std::make_shared<TeardownRevokeCounts>();

        RunOnUIThread([&]
        {
            auto hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
            VERIFY_IS_NOT_NULL(hooks.Get(), label);
            auto resetCountingTarget = wil::scope_exit([hooks]
            {
                if (hooks)
                {
                    hooks->SetCoreEventListenerCountingTarget(nullptr);
                }
            });

            auto element = ref new xaml_controls::Border();
            {
                WRL::ComPtr<::ABI::Microsoft::UI::Xaml::IDependencyObject> elementDO;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(element)->QueryInterface(IID_PPV_ARGS(&elementDO)), label);
                hooks->SetCoreEventListenerCountingTarget(elementDO.Get());
            }

            UINT32 adds = 0;
            UINT32 removes = 0;
            hooks->GetCoreEventListenerCounts(&adds, &removes);
            VERIFY_ARE_EQUAL(0u, adds, label);
            VERIFY_ARE_EQUAL(0u, removes, label);

            auto revokeAction = attachAndBuildRevokeAction(element, hooks.Get(), state);

            hooks->GetCoreEventListenerCounts(&adds, &removes);
            VERIFY_ARE_EQUAL(1u, adds, label);
            VERIFY_ARE_EQUAL(0u, removes, label);

            {
                auto revoker = WRL::Make<TeardownEventRevoker>(std::move(revokeAction));
                VERIFY_IS_NOT_NULL(revoker.Get(), label);
                element->Tag = reinterpret_cast<Platform::Object^>(static_cast<IInspectable*>(revoker.Get()));
            }

            // Release the sole reference to element so OnFinalRelease -> DisconnectFrameworkPeerCore ->
            // ClearPeerReferences destroys TeardownEventRevoker synchronously while m_pDO is still non-null.
            element = nullptr;

            UINT32 addsAfterTeardown = 0;
            UINT32 removesAfterTeardown = 0;
            hooks->GetCoreEventListenerCounts(&addsAfterTeardown, &removesAfterTeardown);
            hooks->SetCoreEventListenerCountingTarget(nullptr);

            VERIFY_IS_TRUE(state->revoked, label);
            VERIFY_SUCCEEDED(state->removeHr, label);
            VERIFY_SUCCEEDED(state->reentrantAddHr, label);
            VERIFY_ARE_EQUAL(1u, state->addsBeforeRevoke, label);
            VERIFY_ARE_EQUAL(1u, state->removesBeforeRevoke, label);
            VERIFY_ARE_EQUAL(1u, state->addsAfterRemove, label);
            VERIFY_ARE_EQUAL(1u, state->removesAfterRemove, label);
            VERIFY_ARE_EQUAL(1u, state->addsAfterReentrantAdd, label);
            VERIFY_ARE_EQUAL(1u, state->removesAfterReentrantAdd, label);
            VERIFY_ARE_EQUAL(1u, addsAfterTeardown, label);
            VERIFY_ARE_EQUAL(1u, removesAfterTeardown, label);
        });
        TestServices::WindowHelper->WaitForIdle();
    };

    RunOnUIThread([]
    {
        TestServices::ThemingHelper->UnsetApplicationRequestedTheme();
    });
    TestServices::WindowHelper->WaitForIdle();

    // 1. CEventSource (ActualThemeChanged): single core disconnect, no duplicate RemoveThemeChangedListener,
    //    and no re-entrant AddEventListener during ClearPeerReferences.
    verifySingleEventTeardown(
        L"ActualThemeChanged",
        [](xaml_controls::Border^ element,
           HostingCoverageXamlTestHooks::IXamlTestHooks* rawHooks,
           const std::shared_ptr<TeardownRevokeCounts>& state) -> std::function<void()>
        {
            auto themeToken = element->ActualThemeChanged +=
                ref new TypedEventHandler<xaml::FrameworkElement^, Object^>([](xaml::FrameworkElement^, Object^) {});
            auto reentrantHandler =
                ref new TypedEventHandler<xaml::FrameworkElement^, Object^>([](xaml::FrameworkElement^, Object^) {});

            auto elementAsFE = safe_cast<xaml::FrameworkElement^>(element);
            auto* rawFE = reinterpret_cast<::ABI::Microsoft::UI::Xaml::IFrameworkElement*>(elementAsFE);

            WRL::ComPtr<::ABI::Windows::Foundation::ITypedEventHandler<::ABI::Microsoft::UI::Xaml::FrameworkElement*, IInspectable*>> reentrantHandlerAbi;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(reentrantHandler)->QueryInterface(IID_PPV_ARGS(&reentrantHandlerAbi)));

            WRL::ComPtr<HostingCoverageXamlTestHooks::IXamlTestHooks> hooks(rawHooks);
            ::EventRegistrationToken rawToken{ themeToken.Value };

            return [state, hooks, rawFE, rawToken, reentrantHandlerAbi]()
            {
                state->revoked = true;
                hooks->GetCoreEventListenerCounts(&state->addsBeforeRevoke, &state->removesBeforeRevoke);
                state->removeHr = rawFE->remove_ActualThemeChanged(rawToken);
                hooks->GetCoreEventListenerCounts(&state->addsAfterRemove, &state->removesAfterRemove);
                ::EventRegistrationToken reentrantToken{};
                state->reentrantAddHr = rawFE->add_ActualThemeChanged(reentrantHandlerAbi.Get(), &reentrantToken);
                hooks->GetCoreEventListenerCounts(&state->addsAfterReentrantAdd, &state->removesAfterReentrantAdd);
            };
        });

    // 2. CRoutedEventSource via += / -= (GotFocus): exact 1 core removal and 0 adds during revocation.
    verifySingleEventTeardown(
        L"GotFocus",
        [](xaml_controls::Border^ element,
           HostingCoverageXamlTestHooks::IXamlTestHooks* rawHooks,
           const std::shared_ptr<TeardownRevokeCounts>& state) -> std::function<void()>
        {
            auto gotFocusToken = element->GotFocus +=
                ref new xaml::RoutedEventHandler([](Object^, xaml::RoutedEventArgs^) {});
            auto reentrantHandler =
                ref new xaml::RoutedEventHandler([](Object^, xaml::RoutedEventArgs^) {});

            auto elementAsUIE = safe_cast<xaml::UIElement^>(element);
            auto* rawUIE = reinterpret_cast<::ABI::Microsoft::UI::Xaml::IUIElement*>(elementAsUIE);

            WRL::ComPtr<::ABI::Microsoft::UI::Xaml::IRoutedEventHandler> reentrantHandlerAbi;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(reentrantHandler)->QueryInterface(IID_PPV_ARGS(&reentrantHandlerAbi)));

            WRL::ComPtr<HostingCoverageXamlTestHooks::IXamlTestHooks> hooks(rawHooks);
            ::EventRegistrationToken rawToken{ gotFocusToken.Value };

            return [state, hooks, rawUIE, rawToken, reentrantHandlerAbi]()
            {
                state->revoked = true;
                hooks->GetCoreEventListenerCounts(&state->addsBeforeRevoke, &state->removesBeforeRevoke);
                state->removeHr = rawUIE->remove_GotFocus(rawToken);
                hooks->GetCoreEventListenerCounts(&state->addsAfterRemove, &state->removesAfterRemove);
                ::EventRegistrationToken reentrantToken{};
                state->reentrantAddHr = rawUIE->add_GotFocus(reentrantHandlerAbi.Get(), &reentrantToken);
                hooks->GetCoreEventListenerCounts(&state->addsAfterReentrantAdd, &state->removesAfterReentrantAdd);
            };
        });

    // 3. CRoutedEventSource via UIElement::AddHandler / RemoveHandler (BringIntoViewRequested):
    //    exact 1 core removal and 0 adds during revocation.
    verifySingleEventTeardown(
        L"BringIntoViewRequested",
        [](xaml_controls::Border^ element,
           HostingCoverageXamlTestHooks::IXamlTestHooks* rawHooks,
           const std::shared_ptr<TeardownRevokeCounts>& state) -> std::function<void()>
        {
            auto bringIntoViewHandler =
                ref new TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>([](xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^) {});
            Platform::Object^ boxedBringIntoViewHandler = bringIntoViewHandler;
            element->AddHandler(xaml::UIElement::BringIntoViewRequestedEvent, boxedBringIntoViewHandler, false);

            auto elementAsUIE = safe_cast<xaml::UIElement^>(element);
            auto* rawUIE = reinterpret_cast<::ABI::Microsoft::UI::Xaml::IUIElement*>(elementAsUIE);

            WRL::ComPtr<::ABI::Microsoft::UI::Xaml::IRoutedEvent> bringIntoViewEventAbi;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(xaml::UIElement::BringIntoViewRequestedEvent)->QueryInterface(IID_PPV_ARGS(&bringIntoViewEventAbi)));

            WRL::ComPtr<IInspectable> bringIntoViewHandlerAbi(reinterpret_cast<IInspectable*>(boxedBringIntoViewHandler));
            WRL::ComPtr<HostingCoverageXamlTestHooks::IXamlTestHooks> hooks(rawHooks);

            return [state, hooks, rawUIE, bringIntoViewEventAbi, bringIntoViewHandlerAbi]()
            {
                state->revoked = true;
                hooks->GetCoreEventListenerCounts(&state->addsBeforeRevoke, &state->removesBeforeRevoke);
                state->removeHr = rawUIE->RemoveHandler(bringIntoViewEventAbi.Get(), bringIntoViewHandlerAbi.Get());
                hooks->GetCoreEventListenerCounts(&state->addsAfterRemove, &state->removesAfterRemove);
                state->reentrantAddHr = rawUIE->AddHandler(bringIntoViewEventAbi.Get(), bringIntoViewHandlerAbi.Get(), FALSE);
                hooks->GetCoreEventListenerCounts(&state->addsAfterReentrantAdd, &state->removesAfterReentrantAdd);
            };
        });

    // Exercise CCoreServices::m_elementsWithThemeChangedListener after teardown to confirm
    // re-entrant add_ActualThemeChanged during ClearPeerReferences did not leak a dangling listener.
    RunOnUIThread([]
    {
        TestServices::ThemingHelper->SetApplicationRequestedTheme(xaml::ApplicationTheme::Dark);
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([]
    {
        TestServices::ThemingHelper->SetApplicationRequestedTheme(xaml::ApplicationTheme::Light);
    });
    TestServices::WindowHelper->WaitForIdle();
}

void CoreShutdownTests::EventSourceResubscribeAfterRemovingLastHandlerDeliversEvents()
{
    struct ResubscribeCounts
    {
        int theme1 = 0;
        int theme2 = 0;
        int routed1 = 0;
        int routed2 = 0;
        int directRouted1 = 0;
        int directRouted2 = 0;
    };

    TestServices::WindowHelper->InitializeXaml();
    auto shutdownGuard = wil::scope_exit([]
    {
        TestServices::WindowHelper->ShutdownXaml();
    });

    auto counts = std::make_shared<ResubscribeCounts>();
    xaml_controls::Border^ border = nullptr;
    TypedEventHandler<xaml::FrameworkElement^, Object^>^ themeHandler1 = nullptr;
    TypedEventHandler<xaml::FrameworkElement^, Object^>^ themeHandler2 = nullptr;
    TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>^ routedHandler1 = nullptr;
    TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>^ routedHandler2 = nullptr;

    auto cleanupGuard = wil::scope_exit([&]
    {
        try
        {
            RunOnUIThread([&]
            {
                themeHandler1 = nullptr;
                themeHandler2 = nullptr;
                routedHandler1 = nullptr;
                routedHandler2 = nullptr;
                border = nullptr;
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
        catch (...)
        {
        }
    });

    RunOnUIThread([&]
    {
        border = ref new xaml_controls::Border();
        border->Width = 100;
        border->Height = 100;
        border->RequestedTheme = xaml::ElementTheme::Light;
        TestServices::WindowHelper->WindowContent = border;
    });
    TestServices::WindowHelper->WaitForIdle();

    // 1. CEventSource (ActualThemeChanged): remove last handler, re-subscribe on the same live peer,
    // and ensure removing an unattached token does not disconnect the active handler.
    wf::EventRegistrationToken themeToken1{};
    wf::EventRegistrationToken themeToken2{};

    RunOnUIThread([&]
    {
        themeHandler1 = ref new TypedEventHandler<xaml::FrameworkElement^, Object^>([counts](xaml::FrameworkElement^, Object^)
        {
            ++counts->theme1;
        });
        themeToken1 = border->ActualThemeChanged += themeHandler1;
        border->RequestedTheme = xaml::ElementTheme::Dark;
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->theme1);

    RunOnUIThread([&]
    {
        border->ActualThemeChanged -= themeToken1;
        border->RequestedTheme = xaml::ElementTheme::Light;
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->theme1);

    RunOnUIThread([&]
    {
        // Keep themeHandler1 alive so themeHandler2 cannot reuse its address and collide tokens.
        themeHandler2 = ref new TypedEventHandler<xaml::FrameworkElement^, Object^>([counts](xaml::FrameworkElement^, Object^)
        {
            ++counts->theme2;
        });
        themeToken2 = border->ActualThemeChanged += themeHandler2;
        VERIFY_ARE_NOT_EQUAL(themeToken1.Value, themeToken2.Value);
        border->RequestedTheme = xaml::ElementTheme::Dark;
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->theme1);
    VERIFY_ARE_EQUAL(1, counts->theme2);

    RunOnUIThread([&]
    {
        // Removing a stale token while themeToken2 is the sole handler must not disconnect the event source.
        border->ActualThemeChanged -= themeToken1;
        border->RequestedTheme = xaml::ElementTheme::Light;
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(2, counts->theme2);

    RunOnUIThread([&]
    {
        border->ActualThemeChanged -= themeToken2;
        themeHandler1 = nullptr;
        themeHandler2 = nullptr;
    });
    TestServices::WindowHelper->WaitForIdle();

    // 2. CRoutedEventSource via UIElement::AddHandler/RemoveHandler (keeps the same CRoutedEventSource
    // instance in m_pEventMap across last-handler removal and re-subscription).
    auto routedEvent1 = std::make_shared<Event>();
    auto routedEvent2 = std::make_shared<Event>();

    RunOnUIThread([&]
    {
        routedHandler1 = ref new TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>(
            [counts, routedEvent1](xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^)
            {
                ++counts->routed1;
                routedEvent1->Set();
            });
        routedHandler2 = ref new TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>(
            [counts, routedEvent2](xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^)
            {
                ++counts->routed2;
                routedEvent2->Set();
            });

        border->AddHandler(xaml::UIElement::BringIntoViewRequestedEvent, routedHandler1, false);
        border->StartBringIntoView();
    });
    routedEvent1->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->routed1);

    RunOnUIThread([&]
    {
        border->RemoveHandler(xaml::UIElement::BringIntoViewRequestedEvent, routedHandler1);
        border->StartBringIntoView();
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->routed1);

    RunOnUIThread([&]
    {
        border->AddHandler(xaml::UIElement::BringIntoViewRequestedEvent, routedHandler2, false);
        border->StartBringIntoView();
    });
    routedEvent2->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->routed1);
    VERIFY_ARE_EQUAL(1, counts->routed2);

    routedEvent2->Reset();
    RunOnUIThread([&]
    {
        // Removing an unattached handler while routedHandler2 is the sole handler must not disconnect it.
        border->RemoveHandler(xaml::UIElement::BringIntoViewRequestedEvent, routedHandler1);
        border->StartBringIntoView();
    });
    routedEvent2->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(2, counts->routed2);

    RunOnUIThread([&]
    {
        border->RemoveHandler(xaml::UIElement::BringIntoViewRequestedEvent, routedHandler2);
        routedHandler1 = nullptr;
        routedHandler2 = nullptr;
    });
    TestServices::WindowHelper->WaitForIdle();

    // 3. CRoutedEventSource via += / -= on the same live peer.
    auto directRoutedEvent1 = std::make_shared<Event>();
    auto directRoutedEvent2 = std::make_shared<Event>();
    wf::EventRegistrationToken routedToken1{};
    wf::EventRegistrationToken routedToken2{};

    RunOnUIThread([&]
    {
        routedToken1 = border->BringIntoViewRequested +=
            ref new TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>(
                [counts, directRoutedEvent1](xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^)
                {
                    ++counts->directRouted1;
                    directRoutedEvent1->Set();
                });
        border->StartBringIntoView();
    });
    directRoutedEvent1->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->directRouted1);

    RunOnUIThread([&]
    {
        border->BringIntoViewRequested -= routedToken1;
        border->StartBringIntoView();
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->directRouted1);

    RunOnUIThread([&]
    {
        routedToken2 = border->BringIntoViewRequested +=
            ref new TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>(
                [counts, directRoutedEvent2](xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^)
                {
                    ++counts->directRouted2;
                    directRoutedEvent2->Set();
                });
        border->StartBringIntoView();
    });
    directRoutedEvent2->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, counts->directRouted1);
    VERIFY_ARE_EQUAL(1, counts->directRouted2);

    RunOnUIThread([&]
    {
        border->BringIntoViewRequested -= routedToken2;
    });
    TestServices::WindowHelper->WaitForIdle();
}

} } } } } }
