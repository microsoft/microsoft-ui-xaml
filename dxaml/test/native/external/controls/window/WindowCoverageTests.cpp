// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>
#include "WindowCoverageTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeaturesEnum.h>
#include "TraceConsumerSession.h"
#include "ETWWaiterProxy.h"
#include <microsoft.ui.xaml.window.h> // for IWindowNative
#include <wrl.h>

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>
#include <microsoft.ui.xaml.private.h>
#include <HostingCoverageTestHelpers.h>
#include <HostingCoverageXamlTestHooks.h>
#include <PublicApiCallEventTestHelpers.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace wrl = Microsoft::WRL;
namespace abi_xaml = ::ABI::Microsoft::UI::Xaml;
namespace abi_muc = ::ABI::Microsoft::UI::Composition;

namespace
{
    void VerifyRectsEqual(const wf::Rect& expected, const wf::Rect& actual, const wchar_t* context)
    {
        VERIFY_ARE_EQUAL(expected.X, actual.X, context);
        VERIFY_ARE_EQUAL(expected.Y, actual.Y, context);
        VERIFY_ARE_EQUAL(expected.Width, actual.Width, context);
        VERIFY_ARE_EQUAL(expected.Height, actual.Height, context);
    }

    // An app-provided atlas callback. The desktop Window must neither keep nor call it.
    class AtlasRequestCallbackDouble final
        : public wrl::RuntimeClass<abi_xaml::IAtlasRequestCallback, wrl::FtmBase>
    {
        InspectableClass(nullptr /*internal*/, BaseTrust);

    public:
        IFACEMETHOD(AtlasRequest)(UINT32, UINT32, ::ABI::Windows::Graphics::DirectX::DirectXPixelFormat, ::boolean* result) override
        {
            ++m_calls;
            *result = TRUE;
            return S_OK;
        }

        LONG Calls() const { return m_calls.load(); }

    private:
        std::atomic<LONG> m_calls{ 0 };
    };

    // Calls an IWindowPrivate member on the UI thread and checks the desktop contract: E_NOTIMPL. Members that
    // originate an error should also report E_NOTIMPL in the thread's restricted error info; mismatches are collected
    // so that every member is still called and logged.
    void VerifyNotImplemented(
        const wchar_t* member,
        bool originatesError,
        const std::function<HRESULT()>& call,
        std::vector<std::wstring>& errorInfoMismatches)
    {
        ClearRestrictedErrorInfo();
        const HRESULT hr = call();
        const HRESULT originated = TakeOriginatedError();
        LOG_OUTPUT(L"%s returned 0x%08X, originated error 0x%08X", member, hr, originated);
        VERIFY_ARE_EQUAL(E_NOTIMPL, hr, member);
        if (originatesError && originated != E_NOTIMPL)
        {
            errorInfoMismatches.emplace_back(member);
        }
    }

    // Windows.UI.Composition brushes for ICompositionSupportsSystemBackdrop. The test's Xaml UI thread has no
    // Windows.System.DispatcherQueue, which a system Compositor needs, so the Compositor lives on a dedicated
    // DispatcherQueue thread and is released there.
    struct SystemBrushes
    {
        ::Windows::UI::Composition::Compositor^ compositor;
        ::Windows::UI::Composition::CompositionColorBrush^ first;
        ::Windows::UI::Composition::CompositionColorBrush^ second;
        HRESULT hr = S_OK;
    };

    class SystemCompositorThread
    {
    public:
        SystemCompositorThread()
            : m_controller(::Windows::System::DispatcherQueueController::CreateOnDedicatedThread())
        {
        }

        ~SystemCompositorThread()
        {
            ShutdownNoThrow();
        }

        SystemCompositorThread(const SystemCompositorThread&) = delete;
        SystemCompositorThread& operator=(const SystemCompositorThread&) = delete;
        SystemCompositorThread(SystemCompositorThread&&) = delete;
        SystemCompositorThread& operator=(SystemCompositorThread&&) = delete;

        std::shared_ptr<SystemBrushes> CreateBrushes()
        {
            auto brushes = std::make_shared<SystemBrushes>();
            auto created = std::make_shared<Event>();
            m_brushes = brushes;

            const bool queued = m_controller->DispatcherQueue->TryEnqueue(ref new ::Windows::System::DispatcherQueueHandler([brushes, created]()
            {
                try
                {
                    brushes->compositor = ref new ::Windows::UI::Composition::Compositor();
                    brushes->first = brushes->compositor->CreateColorBrush(::Microsoft::UI::ColorHelper::FromArgb(255, 255, 0, 0));
                    brushes->second = brushes->compositor->CreateColorBrush(::Microsoft::UI::ColorHelper::FromArgb(255, 0, 0, 255));
                }
                catch (Platform::Exception^ e)
                {
                    brushes->hr = e->HResult;
                }
                created->Set();
            }));
            VERIFY_IS_TRUE(queued);
            created->WaitForDefault();
            return brushes;
        }

        void ShutdownNoThrow() noexcept
        {
            if (m_controller == nullptr)
            {
                return;
            }

            try
            {
                if (auto brushes = m_brushes)
                {
                    auto released = std::make_shared<Event>();
                    if (m_controller->DispatcherQueue->TryEnqueue(ref new ::Windows::System::DispatcherQueueHandler([brushes, released]()
                    {
                        brushes->first = nullptr;
                        brushes->second = nullptr;
                        brushes->compositor = nullptr;
                        released->Set();
                    })))
                    {
                        std::ignore = released->WaitForNoThrow(std::chrono::seconds(10));
                    }
                    m_brushes.reset();
                }

                auto shutDown = std::make_shared<Event>();
                auto action = m_controller->ShutdownQueueAsync();
                action->Completed = ref new wf::AsyncActionCompletedHandler([shutDown](wf::IAsyncAction^, wf::AsyncStatus)
                {
                    shutDown->Set();
                });
                if (!shutDown->WaitForNoThrow(std::chrono::seconds(10)))
                {
                    LOG_OUTPUT(L"The compositor DispatcherQueue did not shut down in time.");
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Shutting down the compositor DispatcherQueue failed.");
            }
            m_controller = nullptr;
        }

    private:
        ::Windows::System::DispatcherQueueController^ m_controller;
        std::shared_ptr<SystemBrushes> m_brushes;
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    bool WindowCoverageTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WindowCoverageTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WindowCoverageTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WindowCoverageTests::VisibleAndDispatcherTrackWindowState()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorReportingGuard;

        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        ScopedDesktopWindow window;
        wrl::ComPtr<abi_xaml::IWindow> abiWindow;
        auto releaseAbi = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow(abiWindow); });
        HWND hwnd = nullptr;
        bool ready = false;

        RunOnUIThread([&]()
        {
            window.Create();
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetWindowHandle(window.get());
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window.get())->QueryInterface(IID_PPV_ARGS(&abiWindow)));

            LOG_OUTPUT(L"Before Activate the HWND is not shown, so the Window is not visible.");
            VERIFY_IS_FALSE(!!::IsWindowVisible(hwnd));
            VERIFY_IS_FALSE(window->Visible);
            VERIFY_IS_NULL(window->Dispatcher, L"Dispatcher is always null for a desktop Window");

            LOG_OUTPUT(L"A null out-pointer is rejected.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, abiWindow->get_Visible(nullptr));
            VERIFY_ARE_EQUAL(E_INVALIDARG, abiWindow->get_Dispatcher(nullptr));
            ClearRestrictedErrorInfo();
            ready = true;
        });
        if (!ready)
        {
            return;
        }

        RunOnUIThread([&]() { VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Activate(); })); });
        VERIFY_IS_TRUE(WaitForUICondition([&]() { return !!::IsWindowVisible(hwnd); }, L"the activated Window to be shown"));

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(!!::IsIconic(hwnd));
            VERIFY_IS_TRUE(window->Visible, L"A shown, restored Window is visible");
            VERIFY_IS_NULL(window->Dispatcher);
        });

        LOG_OUTPUT(L"From another thread, Visible is rejected but Dispatcher is not thread-bound.");
        {
            ::boolean visible = TRUE;
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, abiWindow->get_Visible(&visible));

            auto sentinel = reinterpret_cast<::ABI::Windows::UI::Core::ICoreDispatcher*>(static_cast<uintptr_t>(0x10));
            ::ABI::Windows::UI::Core::ICoreDispatcher* dispatcher = sentinel;
            VERIFY_ARE_EQUAL(S_OK, abiWindow->get_Dispatcher(&dispatcher));
            VERIFY_IS_NULL(dispatcher);
            if (dispatcher != nullptr && dispatcher != sentinel)
            {
                dispatcher->Release();
            }
            ClearRestrictedErrorInfo();
        }

        LOG_OUTPUT(L"A minimized Window is not visible even though its HWND keeps WS_VISIBLE.");
        bool minimized = false;
        RunOnUIThread([&]()
        {
            auto presenter = dynamic_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
            VERIFY_IS_NOT_NULL(presenter);
            VERIFY_SUCCEEDED(CallAndGetHResult([&]() { presenter->Minimize(); }));
        });
        minimized = WaitForUICondition([&]() { return !!::IsIconic(hwnd); }, L"the Window to be minimized");
        VERIFY_IS_TRUE(minimized);
        if (minimized)
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(!!::IsWindowVisible(hwnd));
                VERIFY_IS_FALSE(window->Visible, L"A minimized Window is not visible");
            });

            RunOnUIThread([&]()
            {
                auto presenter = dynamic_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(window->AppWindow->Presenter);
                VERIFY_IS_NOT_NULL(presenter);
                VERIFY_SUCCEEDED(CallAndGetHResult([&]() { presenter->Restore(); }));
            });
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return !::IsIconic(hwnd); }, L"the Window to be restored"));
            RunOnUIThread([&]() { VERIFY_IS_TRUE(window->Visible, L"A restored Window is visible again"); });
        }

        LOG_OUTPUT(L"A hidden Window that is not minimized is not visible.");
        RunOnUIThread([&]() { VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->AppWindow->Hide(); })); });
        if (WaitForUICondition([&]() { return !::IsWindowVisible(hwnd); }, L"the Window to be hidden"))
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_FALSE(!!::IsIconic(hwnd));
                VERIFY_IS_FALSE(window->Visible, L"A hidden Window is not visible");
            });

            RunOnUIThread([&]() { VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->AppWindow->Show(false); })); });
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return !!::IsWindowVisible(hwnd); }, L"the Window to be shown again"));
            RunOnUIThread([&]() { VERIFY_IS_TRUE(window->Visible, L"A shown Window is visible again"); });
        }
        else
        {
            VERIFY_FAIL(L"AppWindow.Hide did not hide the HWND.");
        }

        LOG_OUTPUT(L"After Close, Visible reports the closed-window error while Dispatcher stays null.");
        RunOnUIThread([&]() { VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Close(); })); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_THROWS_SPECIFIC_WINRT((void)window->Visible, Platform::Exception^,
                [](Platform::Exception^ ex) { return ex->HResult == HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION); });

            ::boolean visible = TRUE;
            VERIFY_ARE_EQUAL(HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION), abiWindow->get_Visible(&visible));
            ClearRestrictedErrorInfo();

            VERIFY_IS_NULL(window->Dispatcher);
        });
    }

    void WindowCoverageTests::PrivateWindowApisReportNotImplementedOnDesktop()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorReportingGuard;

        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        ScopedDesktopWindow window;
        wrl::ComPtr<abi_xaml::IWindowPrivate> windowPrivate;
        wrl::ComPtr<abi_xaml::IDependencyObject> contentAsDO;
        wrl::ComPtr<AtlasRequestCallbackDouble> callback;
        auto releaseAbi = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow(windowPrivate, contentAsDO, callback); });
        HWND hwnd = nullptr;
        RECT boundsBefore{};
        bool ready = false;

        RunOnUIThread([&]()
        {
            window.Create();
            auto content = ref new xaml_controls::Grid();
            window->Content = content;
            hwnd = GetWindowHandle(window.get());
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window.get())->QueryInterface(IID_PPV_ARGS(&windowPrivate)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(content)->QueryInterface(IID_PPV_ARGS(&contentAsDO)));
            callback = wrl::Make<AtlasRequestCallbackDouble>();
            VERIFY_IS_NOT_NULL(callback.Get());
            VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Activate(); }));
            ready = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!ready)
        {
            return;
        }

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(window->Visible);
            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &boundsBefore));

            LOG_OUTPUT(L"Arguments are validated before the desktop implementation runs.");
            ::ABI::Windows::Foundation::Rect rect{ 1.0f, 2.0f, 3.0f, 4.0f };
            VERIFY_ARE_EQUAL(E_INVALIDARG, windowPrivate->GetWindowContentBoundsForElement(nullptr, &rect));
            VERIFY_ARE_EQUAL(E_INVALIDARG, windowPrivate->GetWindowContentBoundsForElement(nullptr, nullptr));
            VERIFY_ARE_EQUAL(E_INVALIDARG, windowPrivate->GetWindowContentBoundsForElement(contentAsDO.Get(), nullptr));
            VERIFY_ARE_EQUAL(E_INVALIDARG, windowPrivate->get_TransparentBackground(nullptr));
            ClearRestrictedErrorInfo();

            LOG_OUTPUT(L"Every IWindowPrivate member is not implemented for a desktop Window.");
            // Show and Hide fail without originating an error, so only their HRESULT is checked.
            std::vector<std::wstring> errorInfoMismatches;
            ::boolean transparent = TRUE;
            VerifyNotImplemented(L"get_TransparentBackground", true, [&]() { return windowPrivate->get_TransparentBackground(&transparent); }, errorInfoMismatches);
            VerifyNotImplemented(L"put_TransparentBackground(TRUE)", true, [&]() { return windowPrivate->put_TransparentBackground(TRUE); }, errorInfoMismatches);
            VerifyNotImplemented(L"put_TransparentBackground(FALSE)", true, [&]() { return windowPrivate->put_TransparentBackground(FALSE); }, errorInfoMismatches);
            VerifyNotImplemented(L"Show", false, [&]() { return windowPrivate->Show(); }, errorInfoMismatches);
            VerifyNotImplemented(L"Hide", false, [&]() { return windowPrivate->Hide(); }, errorInfoMismatches);
            VerifyNotImplemented(L"SetAtlasSizeHint", true, [&]() { return windowPrivate->SetAtlasSizeHint(256, 256); }, errorInfoMismatches);
            VerifyNotImplemented(L"ReleaseGraphicsDeviceOnSuspend(TRUE)", true, [&]() { return windowPrivate->ReleaseGraphicsDeviceOnSuspend(TRUE); }, errorInfoMismatches);
            VerifyNotImplemented(L"ReleaseGraphicsDeviceOnSuspend(FALSE)", true, [&]() { return windowPrivate->ReleaseGraphicsDeviceOnSuspend(FALSE); }, errorInfoMismatches);
            VerifyNotImplemented(L"SetAtlasRequestCallback(null)", true, [&]() { return windowPrivate->SetAtlasRequestCallback(nullptr); }, errorInfoMismatches);

            const ULONG callbackReferences = GetReferenceCount(callback.Get());
            VerifyNotImplemented(L"SetAtlasRequestCallback(callback)", true, [&]() { return windowPrivate->SetAtlasRequestCallback(callback.Get()); }, errorInfoMismatches);
            VERIFY_ARE_EQUAL(callbackReferences, GetReferenceCount(callback.Get()), L"The rejected callback is not retained");

            rect = { 1.0f, 2.0f, 3.0f, 4.0f };
            VerifyNotImplemented(L"GetWindowContentBoundsForElement", true, [&]() { return windowPrivate->GetWindowContentBoundsForElement(contentAsDO.Get(), &rect); }, errorInfoMismatches);

            for (const auto& member : errorInfoMismatches)
            {
                LOG_OUTPUT(L"%s did not report E_NOTIMPL in the restricted error info.", member.c_str());
            }
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(errorInfoMismatches.size()),
                L"Members that originate an error report E_NOTIMPL in the restricted error info");
        });

        LOG_OUTPUT(L"Calls from a thread other than the Window's UI thread are rejected before the implementation.");
        {
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->Show());
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->Hide());
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->put_TransparentBackground(TRUE));
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->SetAtlasSizeHint(256, 256));
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->ReleaseGraphicsDeviceOnSuspend(TRUE));
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->SetAtlasRequestCallback(nullptr));

            ::boolean transparent = TRUE;
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->get_TransparentBackground(&transparent));

            ::ABI::Windows::Foundation::Rect rect{ 1.0f, 2.0f, 3.0f, 4.0f };
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->GetWindowContentBoundsForElement(contentAsDO.Get(), &rect));

            // A null element off the UI thread is rejected; which of the two checks reports it is not part of the
            // contract.
            const HRESULT nullElementResult = windowPrivate->GetWindowContentBoundsForElement(nullptr, &rect);
            LOG_OUTPUT(L"Off-thread GetWindowContentBoundsForElement(null) returned 0x%08X", nullElementResult);
            VERIFY_IS_TRUE(nullElementResult == E_INVALIDARG || nullElementResult == RPC_E_WRONG_THREAD,
                L"A null element from another thread is rejected");
            ClearRestrictedErrorInfo();
        }

        LOG_OUTPUT(L"None of the calls changed the Window.");
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(!!::IsWindowVisible(hwnd), L"Show/Hide must not change the HWND visibility");
            VERIFY_IS_FALSE(!!::IsIconic(hwnd));
            VERIFY_IS_TRUE(window->Visible);
            VERIFY_IS_TRUE(window->AppWindow->IsVisible);

            RECT boundsAfter{};
            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &boundsAfter));
            VERIFY_IS_TRUE(!!::EqualRect(&boundsBefore, &boundsAfter), L"The Window bounds are unchanged");

            VERIFY_ARE_EQUAL(0L, callback->Calls(), L"The rejected atlas callback is never called");
        });
    }

    void WindowCoverageTests::InterfaceSurfaceAnswersEveryReportedInterface()
    {
        TestCleanupWrapper cleanup;

        ScopedDesktopWindow window;

        RunOnUIThread([&]()
        {
            window.Create();
            auto inspectable = reinterpret_cast<IInspectable*>(window.get());
            IUnknown* identity = IdentityOf(inspectable);
            VERIFY_IS_NOT_NULL(identity);

            wrl::Wrappers::HString className;
            VERIFY_SUCCEEDED(inspectable->GetRuntimeClassName(className.GetAddressOf()));
            VERIFY_ARE_EQUAL(0, wcscmp(L"Microsoft.UI.Xaml.Window", className.GetRawBuffer(nullptr)));

            ULONG iidCount = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(inspectable->GetIids(&iidCount, &iids));
            auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(iids); });
            LOG_OUTPUT(L"GetIids reported %u interfaces.", iidCount);
            VERIFY_IS_TRUE(iidCount > 0 && iids != nullptr);
            if (iids == nullptr)
            {
                return;
            }

            for (ULONG i = 0; i < iidCount; ++i)
            {
                wchar_t iidText[40] = {};
                VERIFY_IS_TRUE(::StringFromGUID2(iids[i], iidText, ARRAYSIZE(iidText)) > 0);

                wrl::ComPtr<IUnknown> reported;
                const HRESULT hr = inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(reported.GetAddressOf()));
                LOG_OUTPUT(L"  %s: QueryInterface 0x%08X", iidText, hr);
                VERIFY_SUCCEEDED(hr, iidText);
                if (SUCCEEDED(hr))
                {
                    VERIFY_ARE_EQUAL(identity, IdentityOf(reported.Get()), iidText);
                }
            }

            const auto isReported = [&](REFIID iid)
            {
                return std::any_of(iids, iids + iidCount, [&](const IID& reported) { return !!::IsEqualGUID(reported, iid); });
            };
            VERIFY_IS_TRUE(isReported(__uuidof(abi_xaml::IWindow)), L"IWindow");
            VERIFY_IS_TRUE(isReported(__uuidof(abi_xaml::IWindow2)), L"IWindow2");
            VERIFY_IS_TRUE(isReported(__uuidof(abi_muc::ICompositionSupportsSystemBackdrop)), L"ICompositionSupportsSystemBackdrop");

            LOG_OUTPUT(L"The private and native interfaces are implemented by the same object.");
            wrl::ComPtr<abi_xaml::IWindowPrivate> windowPrivate;
            VERIFY_SUCCEEDED(inspectable->QueryInterface(IID_PPV_ARGS(&windowPrivate)));
            VERIFY_ARE_EQUAL(identity, IdentityOf(windowPrivate.Get()));

            wrl::ComPtr<IWindowNative> windowNative;
            VERIFY_SUCCEEDED(inspectable->QueryInterface(IID_PPV_ARGS(&windowNative)));
            VERIFY_ARE_EQUAL(identity, IdentityOf(windowNative.Get()));

            wrl::ComPtr<abi_xaml::IUIElement> notImplemented;
            VERIFY_ARE_EQUAL(E_NOINTERFACE, inspectable->QueryInterface(IID_PPV_ARGS(&notImplemented)),
                L"A Window is not a UIElement");
            VERIFY_IS_NULL(notImplemented.Get());
        });
    }

    void WindowCoverageTests::PrivateMoveWindowRepositionsWithoutActivating()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorReportingGuard;

        auto activations = std::make_shared<std::atomic<int>>(0);
        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        ScopedDesktopWindow window;
        auto activatedRegistration = CreateSafeEventRegistration(xaml::Window, Activated);
        wrl::ComPtr<abi_xaml::IWindowPrivate> windowPrivate;
        auto releaseAbi = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow(windowPrivate); });
        HWND hwnd = nullptr;
        bool ready = false;

        // Physical pixels, as SetWindowPos takes them.
        const RECT target{ 120, 140, 120 + 520, 140 + 420 };

        RunOnUIThread([&]()
        {
            window.Create();
            window->Content = ref new xaml_controls::Grid();
            hwnd = GetWindowHandle(window.get());
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window.get())->QueryInterface(IID_PPV_ARGS(&windowPrivate)));
            VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Activate(); }));
            ready = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!ready)
        {
            return;
        }

        LOG_OUTPUT(L"Give the foreground back to the test host so that the Window is in the background.");
        TestServices::WindowHelper->RestoreForegroundWindow();
        TestServices::WindowHelper->WaitForIdle();

        HWND foregroundBefore = nullptr;
        bool moved = false;
        RunOnUIThread([&]()
        {
            foregroundBefore = ::GetForegroundWindow();
            LOG_OUTPUT(L"Foreground window: %p, test Window: %p", foregroundBefore, hwnd);
            VERIFY_IS_TRUE(foregroundBefore != hwnd, L"Precondition: the test Window is not the foreground window");
            if (foregroundBefore == hwnd)
            {
                return;
            }

            RECT before{};
            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &before));
            VERIFY_IS_FALSE(!!::EqualRect(&before, &target), L"Precondition: the Window is not already at the target bounds");

            activatedRegistration.Attach(window.get(),
                ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowActivatedEventArgs^>(
                    [activations](Platform::Object^, xaml::WindowActivatedEventArgs^ args)
                {
                    if (args->WindowActivationState != xaml::WindowActivationState::Deactivated)
                    {
                        ++(*activations);
                    }
                }));

            const HRESULT hr = windowPrivate->MoveWindow(target.left, target.top, target.right - target.left, target.bottom - target.top);
            LOG_OUTPUT(L"IWindowPrivate::MoveWindow returned 0x%08X", hr);
            VERIFY_ARE_EQUAL(S_OK, hr);

            RECT after{};
            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &after));
            LOG_OUTPUT(L"Window rect after MoveWindow: (%ld,%ld)-(%ld,%ld)", after.left, after.top, after.right, after.bottom);
            VERIFY_IS_TRUE(!!::EqualRect(&target, &after), L"The Window is at the requested bounds when MoveWindow returns");
            VERIFY_ARE_EQUAL(foregroundBefore, ::GetForegroundWindow(), L"MoveWindow does not activate the Window");
            moved = true;
        });
        if (!moved)
        {
            return;
        }

        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            RECT settled{};
            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &settled));
            VERIFY_IS_TRUE(!!::EqualRect(&target, &settled), L"The bounds stay as requested");

            auto appWindow = window->AppWindow;
            VERIFY_ARE_EQUAL(target.left, static_cast<LONG>(appWindow->Position.X));
            VERIFY_ARE_EQUAL(target.top, static_cast<LONG>(appWindow->Position.Y));
            VERIFY_ARE_EQUAL(target.right - target.left, static_cast<LONG>(appWindow->Size.Width));
            VERIFY_ARE_EQUAL(target.bottom - target.top, static_cast<LONG>(appWindow->Size.Height));

            VERIFY_ARE_EQUAL(foregroundBefore, ::GetForegroundWindow());
            VERIFY_ARE_EQUAL(0, activations->load(), L"Window.Activated is not raised by MoveWindow");
            activatedRegistration.Detach();
        });

        LOG_OUTPUT(L"MoveWindow from another thread is rejected and does not move the Window.");
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, windowPrivate->MoveWindow(300, 260, 400, 300));
        ClearRestrictedErrorInfo();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            RECT afterRejected{};
            VERIFY_IS_TRUE(!!::GetWindowRect(hwnd, &afterRejected));
            VERIFY_IS_TRUE(!!::EqualRect(&target, &afterRejected));
        });
    }

    void WindowCoverageTests::CompositionBackdropBrushRoundTrips()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorReportingGuard;

        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        SystemCompositorThread compositorThread;
        ScopedDesktopWindow window;
        wrl::ComPtr<abi_muc::ICompositionSupportsSystemBackdrop> abiBackdrop;
        bool windowClosed = false;
        // Clears the brush (only while the Window is open: the backdrop members must not be used on the UI thread of a
        // closed Window) and releases the interface on the UI thread.
        auto clearBackdrop = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (abiBackdrop && !windowClosed)
                    {
                        const HRESULT hr = abiBackdrop->put_SystemBackdrop(nullptr);
                        if (FAILED(hr))
                        {
                            LOG_OUTPUT(L"Clearing the backdrop brush during cleanup failed: 0x%08X", hr);
                        }
                    }
                    abiBackdrop.Reset();
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Clearing the backdrop brush on the UI thread failed.");
            }
        });

        auto brushes = compositorThread.CreateBrushes();
        LOG_OUTPUT(L"Creating the system composition brushes returned 0x%08X", brushes->hr);
        VERIFY_SUCCEEDED(brushes->hr);
        if (FAILED(brushes->hr) || brushes->first == nullptr || brushes->second == nullptr)
        {
            return;
        }

        bool ready = false;
        RunOnUIThread([&]()
        {
            window.Create();
            window->Content = ref new xaml_controls::Grid();
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window.get())->QueryInterface(IID_PPV_ARGS(&abiBackdrop)));
            VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Activate(); }));
            ready = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!ready)
        {
            return;
        }

        bool set = false;
        RunOnUIThread([&]()
        {
            auto backdrop = safe_cast<Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^>(window.get());
            VERIFY_IS_NULL(backdrop->SystemBackdrop, L"A Window without a SystemBackdrop has no backdrop brush");
            VERIFY_ARE_EQUAL(E_INVALIDARG, abiBackdrop->get_SystemBackdrop(nullptr));
            ClearRestrictedErrorInfo();

            HRESULT hr = CallAndGetHResult([&]() { backdrop->SystemBackdrop = brushes->first; });
            LOG_OUTPUT(L"Setting the first brush returned 0x%08X", hr);
            VERIFY_SUCCEEDED(hr);
            VERIFY_ARE_EQUAL(IdentityOf(brushes->first), IdentityOf(backdrop->SystemBackdrop), L"The set brush is returned");

            hr = CallAndGetHResult([&]() { backdrop->SystemBackdrop = brushes->second; });
            LOG_OUTPUT(L"Replacing it with the second brush returned 0x%08X", hr);
            VERIFY_SUCCEEDED(hr);
            VERIFY_ARE_EQUAL(IdentityOf(brushes->second), IdentityOf(backdrop->SystemBackdrop), L"The replacement brush is returned");

            VERIFY_IS_NULL(window->SystemBackdrop, L"The composition brush does not set Window.SystemBackdrop");
            set = true;
        });
        if (!set)
        {
            return;
        }

        LOG_OUTPUT(L"Calls from another thread are rejected and change nothing.");
        {
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, abiBackdrop->put_SystemBackdrop(nullptr));

            auto sentinel = reinterpret_cast<::ABI::Windows::UI::Composition::ICompositionBrush*>(static_cast<uintptr_t>(0x10));
            ::ABI::Windows::UI::Composition::ICompositionBrush* brush = sentinel;
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, abiBackdrop->get_SystemBackdrop(&brush));
            VERIFY_IS_NULL(brush, L"The out-value is cleared when the call fails");
            if (brush != nullptr && brush != sentinel)
            {
                reinterpret_cast<IUnknown*>(brush)->Release();
            }
            ClearRestrictedErrorInfo();
        }

        RunOnUIThread([&]()
        {
            auto backdrop = safe_cast<Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^>(window.get());
            VERIFY_ARE_EQUAL(IdentityOf(brushes->second), IdentityOf(backdrop->SystemBackdrop));

            const HRESULT hr = abiBackdrop->put_SystemBackdrop(nullptr);
            LOG_OUTPUT(L"Clearing the brush returned 0x%08X", hr);
            VERIFY_ARE_EQUAL(S_OK, hr);
            VERIFY_IS_NULL(backdrop->SystemBackdrop, L"A null brush clears the backdrop");
            VERIFY_IS_NULL(window->SystemBackdrop);
        });

        LOG_OUTPUT(L"After Close, calls from another thread are still rejected by the thread check first.");
        // Only off-thread calls are made on the closed Window. On its UI thread, the backdrop accessors of a closed Window
        // dereference the DesktopWindowXamlSource that Close released (DesktopWindowImpl get/put_SystemBackdrop have no
        // closed-window check), so they are not called there; once they fail with the closed-window error instead, a
        // UI-thread put/get after Close can be asserted to return HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION).
        windowClosed = true;
        RunOnUIThread([&]() { VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Close(); })); });
        TestServices::WindowHelper->WaitForIdle();
        {
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, abiBackdrop->put_SystemBackdrop(nullptr));

            auto sentinel = reinterpret_cast<::ABI::Windows::UI::Composition::ICompositionBrush*>(static_cast<uintptr_t>(0x10));
            ::ABI::Windows::UI::Composition::ICompositionBrush* brush = sentinel;
            VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, abiBackdrop->get_SystemBackdrop(&brush));
            VERIFY_IS_NULL(brush, L"The out-value is cleared when the call fails");
            if (brush != nullptr && brush != sentinel)
            {
                reinterpret_cast<IUnknown*>(brush)->Release();
            }
            ClearRestrictedErrorInfo();
        }
    }

    void WindowCoverageTests::ShrinkFeatureOverrideInsetsNonIslandVisibleBounds()
    {
        TestCleanupWrapper cleanup;

#ifndef DBG
        WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped,
            L"Only debug builds of Microsoft.UI.Xaml.dll honor the ShrinkApplicationViewVisibleBounds feature.");
#else
        const int feature = static_cast<int>(RuntimeFeatureBehavior::RuntimeEnabledFeature::ShrinkApplicationViewVisibleBounds);
        bool wasEnabled = false;
        TestServices::Utilities->SetRuntimeEnabledFeatureOverride(feature, false, &wasEnabled);
        LOG_OUTPUT(L"ShrinkApplicationViewVisibleBounds was enabled before the test: %d", wasEnabled);
        auto restoreOverride = wil::scope_exit([feature, wasEnabled]()
        {
            try
            {
                bool ignored = false;
                TestServices::Utilities->SetRuntimeEnabledFeatureOverride(feature, wasEnabled, &ignored);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Restoring the ShrinkApplicationViewVisibleBounds override failed.");
            }
        });

        // In the WPF test host the host content is not in a Xaml island: like a null element, it gets the Xaml core
        // window's visible bounds. The island case uses the content of a desktop Window, which lives in that Window's
        // island.
        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        ScopedDesktopWindow window;
        xaml_controls::Grid^ islandContent = nullptr;
        wrl::ComPtr<abi_xaml::IUIElement> islandElement;
        auto releaseIsland = wil::scope_exit([&]()
        {
            ReleaseOnUIThreadNoThrow(islandElement);
            try
            {
                RunOnUIThread([&]() { islandContent = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the island content on the UI thread failed.");
            }
        });

        bool ready = false;
        RunOnUIThread([&]()
        {
            window.Create();
            islandContent = ref new xaml_controls::Grid();
            window->Content = islandContent;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(islandContent)->QueryInterface(IID_PPV_ARGS(&islandElement)));
            VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Activate(); }));
            ready = islandElement != nullptr;
        });
        VERIFY_IS_TRUE(ready);
        if (!ready)
        {
            return;
        }
        const bool islandLaidOut = WaitForUICondition([&]()
        {
            auto xamlRoot = islandContent->XamlRoot;
            return xamlRoot != nullptr && xamlRoot->Size.Width > 0.0f && xamlRoot->Size.Height > 0.0f;
        }, L"the desktop Window's island to have a size");
        VERIFY_IS_TRUE(islandLaidOut);
        if (!islandLaidOut)
        {
            return;
        }

        // An element in an island gets the island's own area as its visible bounds: its origin and its XamlRoot size.
        const auto readIslandBounds = [&](const wchar_t* label)
        {
            HRESULT hr = E_FAIL;
            ::ABI::Windows::Foundation::Rect bounds{ -1.0f, -1.0f, -1.0f, -1.0f };
            wf::Size islandSize(0.0f, 0.0f);
            RunOnUIThread([&]()
            {
                auto hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
                VERIFY_IS_NOT_NULL(hooks.Get());
                if (hooks)
                {
                    hr = hooks->GetVisibleContentBounds(islandElement.Get(), &bounds);
                }
                auto xamlRoot = islandContent->XamlRoot;
                VERIFY_IS_NOT_NULL(xamlRoot);
                if (xamlRoot != nullptr)
                {
                    islandSize = xamlRoot->Size;
                }
            });
            LOG_OUTPUT(L"%s: 0x%08X (%f, %f, %f, %f), island size %f x %f", label, hr,
                bounds.X, bounds.Y, bounds.Width, bounds.Height, islandSize.Width, islandSize.Height);
            VERIFY_ARE_EQUAL(S_OK, hr, label);
            VERIFY_ARE_EQUAL(0.0f, bounds.X, label);
            VERIFY_ARE_EQUAL(0.0f, bounds.Y, label);
            VERIFY_ARE_EQUAL(islandSize.Width, bounds.Width, label);
            VERIFY_ARE_EQUAL(islandSize.Height, bounds.Height, label);
        };

        // Without host content the visible bounds come from the Xaml core's own window, not from an island.
        RunOnUIThread([]() { TestServices::WindowHelper->WindowContent = nullptr; });
        TestServices::WindowHelper->WaitForIdle();
        const auto readVisibleBounds = [](const wchar_t* label)
        {
            const wf::Rect bounds = TestServices::WindowHelper->VisibleBounds;
            LOG_OUTPUT(L"%s: (%f, %f, %f, %f)", label, bounds.X, bounds.Y, bounds.Width, bounds.Height);
            return bounds;
        };

        const wf::Rect baseline = readVisibleBounds(L"Non-island visible bounds, feature off");
        VERIFY_IS_TRUE(baseline.X < 100.0f || baseline.Y < 40.0f, L"Precondition: the baseline is inside the inset area");
        readIslandBounds(L"Island visible bounds, feature off");

        bool ignored = false;
        TestServices::Utilities->SetRuntimeEnabledFeatureOverride(feature, true, &ignored);

        readIslandBounds(L"Island visible bounds, feature on (the feature does not apply to islands)");
        const wf::Rect shrunk = readVisibleBounds(L"Non-island visible bounds, feature on");

        // The test feature guarantees at least 100 logical pixels at the left edge and 40 at the top edge.
        const float leftInset = (std::max)(0.0f, 100.0f - baseline.X);
        const float topInset = (std::max)(0.0f, 40.0f - baseline.Y);
        VERIFY_ARE_EQUAL(baseline.X + leftInset, shrunk.X);
        VERIFY_ARE_EQUAL(baseline.Y + topInset, shrunk.Y);

        // The far edges are additionally limited by the monitor size, so the extents are only bounded from above. The
        // near-edge inset is subtracted from the extents without clamping them at zero (this host's zero-sized
        // baseline gives negative extents), so when nothing is left the extent must just not be positive.
        const float widthAfterInset = baseline.Width - leftInset;
        const float heightAfterInset = baseline.Height - topInset;
        VERIFY_IS_TRUE(shrunk.Width <= (std::max)(0.0f, widthAfterInset), L"Width shrinks by at least the left inset");
        VERIFY_IS_TRUE(shrunk.Height <= (std::max)(0.0f, heightAfterInset), L"Height shrinks by at least the top inset");
        if (widthAfterInset > 0.0f)
        {
            VERIFY_IS_TRUE(shrunk.Width > 0.0f);
        }
        if (heightAfterInset > 0.0f)
        {
            VERIFY_IS_TRUE(shrunk.Height > 0.0f);
        }

        TestServices::Utilities->SetRuntimeEnabledFeatureOverride(feature, false, &ignored);
        VerifyRectsEqual(baseline, readVisibleBounds(L"Non-island visible bounds, feature off again"),
            L"Turning the feature off restores the bounds");
        readIslandBounds(L"Island visible bounds, feature off again");
#endif
    }

    void WindowCoverageTests::WindowApiCallsEmitPublicApiCallEvents()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard errorReportingGuard;

        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        ScopedDesktopWindow window;
        wrl::ComPtr<abi_xaml::IWindowPrivate> windowPrivate;
        wrl::ComPtr<abi_xaml::IDependencyObject> contentAsDO;
        auto releaseAbi = wil::scope_exit([&]() { ReleaseOnUIThreadNoThrow(windowPrivate, contentAsDO); });
        bool ready = false;

        RunOnUIThread([&]()
        {
            window.Create();
            auto content = ref new xaml_controls::Grid();
            window->Content = content;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window.get())->QueryInterface(IID_PPV_ARGS(&windowPrivate)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(content)->QueryInterface(IID_PPV_ARGS(&contentAsDO)));
            ready = windowPrivate && contentAsDO;
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!ready)
        {
            return;
        }

        // Every generated Window method writes a PublicApiCall start event with HR 0 before it runs, and a stop event
        // with its HRESULT when it returns. Other Xaml activity in the process writes PublicApiCall events too, so the
        // events are matched by method name and HR instead of being counted. The trace session keeps the provider
        // enabled for the whole sequence; it requires an event id to be registered, which is not checked.
        TraceConsumerSession traceSession(WINDOWS_UI_XAML_ETW_PROVIDER);
        TraceConsumer::EnableTracingByEventId(ApiFunctionCallStart_value);

        std::vector<std::pair<std::wstring, bool>> observations;
        const auto expectApiCallEvent = [&](const wchar_t* label, Platform::String^ criteria, const std::function<void()>& action)
        {
            observations.emplace_back(label, ObservePublicApiCall(label, criteria, action));
        };

        HRESULT activateResult = E_FAIL;
        expectApiCallEvent(L"Activate", PublicApiCallCriteria(L"Window_Activate", S_OK), [&]()
        {
            RunOnUIThread([&]() { activateResult = CallAndGetHResult([&]() { window->Activate(); }); });
        });

        // Only one waiter per event name can be active and it reports the first matching event, so the start and the
        // stop event of a failing call are each observed on one of two identical calls.
        HRESULT hideResults[2] = { S_OK, S_OK };
        expectApiCallEvent(L"Hide on the UI thread, start event", PublicApiCallCriteria(L"Window_Hide", S_OK), [&]()
        {
            RunOnUIThread([&]() { hideResults[0] = windowPrivate->Hide(); });
        });
        expectApiCallEvent(L"Hide on the UI thread, stop event", PublicApiCallCriteria(L"Window_Hide", E_NOTIMPL), [&]()
        {
            RunOnUIThread([&]() { hideResults[1] = windowPrivate->Hide(); });
        });

        HRESULT offThreadHideResults[2] = { S_OK, S_OK };
        expectApiCallEvent(L"Hide from another thread, start event", PublicApiCallCriteria(L"Window_Hide", S_OK), [&]()
        {
            offThreadHideResults[0] = windowPrivate->Hide();
            ClearRestrictedErrorInfo();
        });
        expectApiCallEvent(L"Hide from another thread, stop event", PublicApiCallCriteria(L"Window_Hide", RPC_E_WRONG_THREAD), [&]()
        {
            offThreadHideResults[1] = windowPrivate->Hide();
            ClearRestrictedErrorInfo();
        });

        // The other IWindowPrivate members report their result in the stop event too: E_NOTIMPL on a desktop Window,
        // and RPC_E_WRONG_THREAD for MoveWindow from another thread (which therefore doesn't move the window).
        HRESULT notImplementedResults[5] = { S_OK, S_OK, S_OK, S_OK, S_OK };
        expectApiCallEvent(L"Show", PublicApiCallCriteria(L"Window_Show", E_NOTIMPL), [&]()
        {
            RunOnUIThread([&]() { notImplementedResults[0] = windowPrivate->Show(); });
        });
        expectApiCallEvent(L"SetAtlasSizeHint", PublicApiCallCriteria(L"Window_SetAtlasSizeHint", E_NOTIMPL), [&]()
        {
            RunOnUIThread([&]() { notImplementedResults[1] = windowPrivate->SetAtlasSizeHint(256, 256); });
        });
        expectApiCallEvent(L"ReleaseGraphicsDeviceOnSuspend", PublicApiCallCriteria(L"Window_ReleaseGraphicsDeviceOnSuspend", E_NOTIMPL), [&]()
        {
            RunOnUIThread([&]() { notImplementedResults[2] = windowPrivate->ReleaseGraphicsDeviceOnSuspend(FALSE); });
        });
        expectApiCallEvent(L"SetAtlasRequestCallback", PublicApiCallCriteria(L"Window_SetAtlasRequestCallback", E_NOTIMPL), [&]()
        {
            RunOnUIThread([&]() { notImplementedResults[3] = windowPrivate->SetAtlasRequestCallback(nullptr); });
        });
        expectApiCallEvent(L"GetWindowContentBoundsForElement", PublicApiCallCriteria(L"Window_GetWindowContentBoundsForElement", E_NOTIMPL), [&]()
        {
            RunOnUIThread([&]()
            {
                ::ABI::Windows::Foundation::Rect rect{};
                notImplementedResults[4] = windowPrivate->GetWindowContentBoundsForElement(contentAsDO.Get(), &rect);
            });
        });
        RunOnUIThread([]() { ClearRestrictedErrorInfo(); });

        HRESULT offThreadMoveResult = S_OK;
        expectApiCallEvent(L"MoveWindow from another thread", PublicApiCallCriteria(L"Window_MoveWindow", RPC_E_WRONG_THREAD), [&]()
        {
            offThreadMoveResult = windowPrivate->MoveWindow(300, 260, 400, 300);
            ClearRestrictedErrorInfo();
        });

        HRESULT closeResult = E_FAIL;
        expectApiCallEvent(L"Close", PublicApiCallCriteria(L"Window_Close", S_OK), [&]()
        {
            RunOnUIThread([&]() { closeResult = CallAndGetHResult([&]() { window->Close(); }); });
        });

        traceSession.Stop();

        LOG_OUTPUT(L"Activate 0x%08X, Hide 0x%08X/0x%08X, off-thread Hide 0x%08X/0x%08X, Close 0x%08X", activateResult,
            hideResults[0], hideResults[1], offThreadHideResults[0], offThreadHideResults[1], closeResult);
        VERIFY_ARE_EQUAL(S_OK, activateResult);
        VERIFY_ARE_EQUAL(E_NOTIMPL, hideResults[0]);
        VERIFY_ARE_EQUAL(E_NOTIMPL, hideResults[1]);
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadHideResults[0]);
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadHideResults[1]);
        VERIFY_ARE_EQUAL(S_OK, closeResult);
        for (const HRESULT result : notImplementedResults)
        {
            VERIFY_ARE_EQUAL(E_NOTIMPL, result);
        }
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadMoveResult);

        for (const auto& observation : observations)
        {
            VERIFY_IS_TRUE(observation.second, observation.first.c_str());
        }
    }

} } } } } }
