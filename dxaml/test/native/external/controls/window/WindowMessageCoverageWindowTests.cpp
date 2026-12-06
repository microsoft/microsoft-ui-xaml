// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowMessageCoverageWindowTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <KeyboardInjectionOverride.h>
#include <HostingCoverageTestHelpers.h>

#include <chrono>
#include <functional>
#include <memory>
#include <tuple>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace
{
    bool IsKeyDown(int virtualKey)
    {
        return (::GetAsyncKeyState(virtualKey) & 0x8000) != 0;
    }

    // Releases Alt and F4 if they are still down after an injection that failed part way, so that no later input is
    // treated as an Alt combination.
    void ReleaseInjectedKeysNoThrow() noexcept
    {
        try
        {
            KeyboardInjectionIgnoreEventWaitOverride noKeyEventWait;
            if (IsKeyDown(VK_F4))
            {
                LOG_OUTPUT(L"F4 is still down; releasing it.");
                TestServices::KeyboardHelper->PressKeySequence(L"$u$_f4");
            }
            if (IsKeyDown(VK_MENU))
            {
                LOG_OUTPUT(L"Alt is still down; releasing it.");
                TestServices::KeyboardHelper->PressKeySequence(L"$u$_alt");
            }
        }
        catch (...)
        {
            LOG_OUTPUT(L"Releasing the injected keys failed.");
        }
    }

    // Written and read only on the UI thread. Handlers capture it by shared_ptr so a late call can't outlive it.
    struct CloseRequestLog
    {
        int closingCount = 0;
        bool closingCancelWasSet = false;
        IUnknown* closingSender = nullptr;
        int closedCount = 0;
        bool closedHandledWasSet = false;
        bool allowClose = false;
        bool handleF4KeyDown = false;
        int f4KeyDownCount = 0;
        int f4KeyDownWithMenuCount = 0;
        std::shared_ptr<Event> closingEvent = std::make_shared<Event>();
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    bool WindowMessageCoverageWindowTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WindowMessageCoverageWindowTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WindowMessageCoverageWindowTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WindowMessageCoverageWindowTests::AltF4InWindowContentRequestsAppWindowClose()
    {
        TestCleanupWrapper cleanup;

        auto restoreForeground = wil::scope_exit([]() { RestoreHostForegroundNoThrow(); });
        ScopedDesktopWindow window;

        xaml_controls::StackPanel^ content = nullptr;
        xaml_controls::Button^ button = nullptr;
        ::Microsoft::UI::Windowing::AppWindow^ appWindow = nullptr;
        wf::EventRegistrationToken closingToken{};
        wf::EventRegistrationToken closedToken{};
        wf::EventRegistrationToken keyDownToken{};
        bool closingAttached = false;
        bool closedAttached = false;
        bool keyDownAttached = false;
        HWND hwnd = nullptr;
        auto log = std::make_shared<CloseRequestLog>();

        // Runs before the Window is closed, so a Closed handler that still cancels can't keep the Window open.
        auto detachAndRelease = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (closingAttached)
                    {
                        try
                        {
                            appWindow->Closing -= closingToken;
                        }
                        catch (Platform::Exception^ e)
                        {
                            LOG_OUTPUT(L"Removing the AppWindow.Closing handler failed: 0x%08X", e->HResult);
                        }
                        closingAttached = false;
                    }
                    if (closedAttached && window.get() != nullptr)
                    {
                        try
                        {
                            window->Closed -= closedToken;
                        }
                        catch (Platform::Exception^ e)
                        {
                            LOG_OUTPUT(L"Removing the Window.Closed handler failed: 0x%08X", e->HResult);
                        }
                        closedAttached = false;
                    }
                    if (keyDownAttached && content != nullptr)
                    {
                        try
                        {
                            content->KeyDown -= keyDownToken;
                        }
                        catch (Platform::Exception^ e)
                        {
                            LOG_OUTPUT(L"Removing the KeyDown handler failed: 0x%08X", e->HResult);
                        }
                        keyDownAttached = false;
                    }
                    button = nullptr;
                    content = nullptr;
                    appWindow = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Detaching the close handlers on the UI thread failed.");
            }
        });

        bool ready = false;
        RunOnUIThread([&]()
        {
            window.Create();
            content = ref new xaml_controls::StackPanel();
            button = ref new xaml_controls::Button();
            button->Content = L"Target";
            content->Children->Append(button);
            window->Content = content;
            hwnd = GetWindowHandle(window.get());
            appWindow = window->AppWindow;
            VERIFY_IS_NOT_NULL(appWindow);

            closingToken = appWindow->Closing += ref new wf::TypedEventHandler<::Microsoft::UI::Windowing::AppWindow^, ::Microsoft::UI::Windowing::AppWindowClosingEventArgs^>(
                [log](::Microsoft::UI::Windowing::AppWindow^ sender, ::Microsoft::UI::Windowing::AppWindowClosingEventArgs^ args)
                {
                    ++log->closingCount;
                    log->closingCancelWasSet = args->Cancel;
                    log->closingSender = IdentityOf(sender);
                    // Keep the Window open so the rest of the test runs on a known state.
                    args->Cancel = true;
                    log->closingEvent->Set();
                });
            closingAttached = true;

            closedToken = window->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [log](Platform::Object^, xaml::WindowEventArgs^ args)
                {
                    ++log->closedCount;
                    log->closedHandledWasSet = args->Handled;
                    if (!log->allowClose)
                    {
                        // Safety net: an unexpected close request must not destroy the Window before the checks.
                        args->Handled = true;
                    }
                });
            closedAttached = true;

            // Bubbles from the focused Button, which doesn't handle F4. Marks F4 handled only for the steps that ask
            // for it, so app code that handles F4 can be shown not to suppress Alt+F4.
            keyDownToken = content->KeyDown += ref new xaml_input::KeyEventHandler(
                [log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                {
                    if (args->Key == ::Windows::System::VirtualKey::F4)
                    {
                        ++log->f4KeyDownCount;
                        if (args->KeyStatus.IsMenuKeyDown)
                        {
                            ++log->f4KeyDownWithMenuCount;
                        }
                        if (log->handleF4KeyDown)
                        {
                            args->Handled = true;
                        }
                    }
                });
            keyDownAttached = true;
            ready = true;
        });
        VERIFY_IS_TRUE(ready);

        RunOnUIThread([&]() { VERIFY_SUCCEEDED(CallAndGetHResult([&]() { window->Activate(); })); });
        bool isForeground = WaitForUICondition([&]() { return ::GetForegroundWindow() == hwnd; }, L"the activated Window to be foreground");
        if (!isForeground)
        {
            RunOnUIThread([&]() { LOG_OUTPUT(L"SetForegroundWindow on the test Window returned %d", ::SetForegroundWindow(hwnd)); });
            isForeground = WaitForUICondition([&]() { return ::GetForegroundWindow() == hwnd; }, L"the test Window to be foreground");
        }
        VERIFY_IS_TRUE(isForeground, L"The test Window must be foreground before any key is injected");
        if (!isForeground)
        {
            return;
        }

        // The Window is foreground as soon as Activate returns, but its content loads later, and Focus refuses an
        // element that is not loaded yet. Focus the Button once it is loaded, and confirm it through the focus
        // manager of its XamlRoot; the island can still be taking Win32 focus, so a refused Focus call is retried.
        TestServices::WindowHelper->WaitForIdle();
        const bool buttonLoaded = WaitForUICondition([&]() { return button->IsLoaded && button->XamlRoot != nullptr; }, L"the Button to be loaded");
        VERIFY_IS_TRUE(buttonLoaded);
        if (!buttonLoaded)
        {
            return;
        }

        bool focusEstablished = false;
        for (int attempt = 1; attempt <= 3 && !focusEstablished; ++attempt)
        {
            RunOnUIThread([&]()
            {
                bool accepted = false;
                const HRESULT hr = CallAndGetHResult([&]() { accepted = button->Focus(xaml::FocusState::Keyboard); });
                LOG_OUTPUT(L"Focus attempt %d returned 0x%08X, accepted=%d, foreground is the test Window: %d",
                    attempt, hr, accepted, ::GetForegroundWindow() == hwnd);
            });
            focusEstablished = WaitForUICondition([&]()
            {
                return IdentityOf(xaml_input::FocusManager::GetFocusedElement(button->XamlRoot)) == IdentityOf(button);
            }, L"the Button to have focus");
        }
        if (!focusEstablished)
        {
            TestServices::Utilities->CaptureScreen(L"AltF4ButtonFocus");
        }
        VERIFY_IS_TRUE(focusEstablished, L"The Button must have focus before any key is injected");
        if (!focusEstablished)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        // Alt+F4 closes whatever window is foreground. Inject only while this Window is foreground, its Button has
        // keyboard focus and no modifier is held; otherwise fail without injecting.
        const auto isSafeToInject = [&](const wchar_t* keys)
        {
            bool safe = false;
            RunOnUIThread([&]()
            {
                const HWND foreground = ::GetForegroundWindow();
                const HWND focusRoot = ::GetAncestor(::GetFocus(), GA_ROOT);
                wchar_t foregroundClass[128] = {};
                std::ignore = ::GetClassNameW(foreground, foregroundClass, ARRAYSIZE(foregroundClass));
                const bool buttonFocused = IdentityOf(xaml_input::FocusManager::GetFocusedElement(button->XamlRoot)) == IdentityOf(button);
                const bool modifierDown = IsKeyDown(VK_MENU) || IsKeyDown(VK_CONTROL) || IsKeyDown(VK_SHIFT) || IsKeyDown(VK_LWIN) || IsKeyDown(VK_RWIN);
                LOG_OUTPUT(L"Before %s: foreground=0x%p (%s) testWindow=0x%p focusRoot=0x%p buttonFocused=%d modifierDown=%d",
                    keys, foreground, foregroundClass, hwnd, focusRoot, buttonFocused, modifierDown);
                safe = foreground == hwnd && focusRoot == hwnd && buttonFocused && !modifierDown;
            });
            return safe;
        };

        LOG_OUTPUT(L"Control: F4 alone is not a close request.");
        VERIFY_IS_TRUE(isSafeToInject(L"F4"), L"F4 is only injected while the test Window is foreground and focused");
        {
            auto releaseKeys = wil::scope_exit([]() { ReleaseInjectedKeysNoThrow(); });
            KeyboardInjectionIgnoreEventWaitOverride noKeyEventWait;
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_f4#$u$_f4");
        }
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"After F4: Closing=%d Closed=%d", log->closingCount, log->closedCount);
            VERIFY_ARE_EQUAL(0, log->closingCount);
            VERIFY_ARE_EQUAL(0, log->closedCount);
        });

        LOG_OUTPUT(L"Alt+F4 with the Button focused is left to the system, which asks the AppWindow to close.");
        VERIFY_IS_TRUE(isSafeToInject(L"Alt+F4"), L"Alt+F4 is only injected while the test Window is foreground and focused");
        {
            auto releaseKeys = wil::scope_exit([]() { ReleaseInjectedKeysNoThrow(); });
            KeyboardInjectionIgnoreEventWaitOverride noKeyEventWait;
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_alt#$d$_f4#$u$_f4#$u$_alt");
        }
        const bool closingRaised = log->closingEvent->WaitForNoThrow(std::chrono::seconds(10));
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"After Alt+F4: closingRaised=%d Closing=%d CancelWasSet=%d senderIsAppWindow=%d Closed=%d IsWindow=%d IsWindowVisible=%d AppWindow.IsVisible=%d",
                closingRaised, log->closingCount, log->closingCancelWasSet, log->closingSender == IdentityOf(appWindow),
                log->closedCount, ::IsWindow(hwnd), ::IsWindowVisible(hwnd), appWindow->IsVisible);

            VERIFY_IS_TRUE(closingRaised, L"Alt+F4 raises AppWindow.Closing");
            VERIFY_ARE_EQUAL(1, log->closingCount);
            VERIFY_IS_FALSE(log->closingCancelWasSet, L"Closing starts uncancelled");
            VERIFY_IS_TRUE(log->closingSender == IdentityOf(appWindow), L"The sender is the Window's AppWindow");

            LOG_OUTPUT(L"The cancelled close leaves the Window open.");
            VERIFY_ARE_EQUAL(0, log->closedCount);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));
            VERIFY_IS_TRUE(!!::IsWindowVisible(hwnd));
            VERIFY_IS_TRUE(appWindow->IsVisible);
            VERIFY_IS_TRUE(IdentityOf(window->Content) == IdentityOf(content), L"The Window keeps its content");
        });

        LOG_OUTPUT(L"With app code marking F4 handled, plain F4 still requests nothing and Alt+F4 still reaches the system.");
        RunOnUIThread([&]()
        {
            log->handleF4KeyDown = true;
            log->f4KeyDownCount = 0;
            log->f4KeyDownWithMenuCount = 0;
        });
        VERIFY_IS_TRUE(isSafeToInject(L"handled F4"), L"F4 is only injected while the test Window is foreground and focused");
        {
            auto releaseKeys = wil::scope_exit([]() { ReleaseInjectedKeysNoThrow(); });
            KeyboardInjectionIgnoreEventWaitOverride noKeyEventWait;
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_f4#$u$_f4");
        }
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"After handled F4: F4 KeyDown=%d (with Alt %d) Closing=%d Closed=%d",
                log->f4KeyDownCount, log->f4KeyDownWithMenuCount, log->closingCount, log->closedCount);
            VERIFY_ARE_EQUAL(1, log->f4KeyDownCount, L"The handler saw the F4 key-down");
            VERIFY_ARE_EQUAL(0, log->f4KeyDownWithMenuCount);
            VERIFY_ARE_EQUAL(1, log->closingCount, L"F4 without Alt is not a close request");
            VERIFY_ARE_EQUAL(0, log->closedCount);
        });

        log->closingEvent->Reset();
        VERIFY_IS_TRUE(isSafeToInject(L"handled Alt+F4"), L"Alt+F4 is only injected while the test Window is foreground and focused");
        {
            auto releaseKeys = wil::scope_exit([]() { ReleaseInjectedKeysNoThrow(); });
            KeyboardInjectionIgnoreEventWaitOverride noKeyEventWait;
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_alt#$d$_f4#$u$_f4#$u$_alt");
        }
        const bool handledClosingRaised = log->closingEvent->WaitForNoThrow(std::chrono::seconds(10));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"After handled Alt+F4: closingRaised=%d F4 KeyDown=%d (with Alt %d) Closing=%d Closed=%d",
                handledClosingRaised, log->f4KeyDownCount, log->f4KeyDownWithMenuCount, log->closingCount, log->closedCount);
            VERIFY_ARE_EQUAL(2, log->f4KeyDownCount, L"The handler saw the Alt+F4 key-down too");
            VERIFY_ARE_EQUAL(1, log->f4KeyDownWithMenuCount, L"The Alt+F4 key-down reports the Alt modifier");
            VERIFY_IS_TRUE(handledClosingRaised, L"Alt+F4 is left to the system even when app code handled the key");
            VERIFY_ARE_EQUAL(2, log->closingCount, L"The handled Alt+F4 raised AppWindow.Closing exactly once more");
            VERIFY_ARE_EQUAL(0, log->closedCount);
            VERIFY_IS_TRUE(!!::IsWindow(hwnd));
            VERIFY_IS_TRUE(appWindow->IsVisible);
        });

        LOG_OUTPUT(L"Window.Close closes the Window and raises Closed once.");
        RunOnUIThread([&]()
        {
            log->allowClose = true;
            const HRESULT hr = CallAndGetHResult([&]() { window->Close(); });
            LOG_OUTPUT(L"Window.Close returned 0x%08X", hr);
            VERIFY_SUCCEEDED(hr);
        });
        VERIFY_IS_TRUE(WaitForUICondition([&]() { return !::IsWindow(hwnd); }, L"the closed Window's HWND to be destroyed"));

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"After Close: Closing=%d Closed=%d HandledWasSet=%d", log->closingCount, log->closedCount, log->closedHandledWasSet);
            VERIFY_ARE_EQUAL(1, log->closedCount);
            VERIFY_IS_FALSE(log->closedHandledWasSet, L"Closed starts unhandled");
            VERIFY_ARE_EQUAL(2, log->closingCount, L"A programmatic close is not a system close request");
        });
    }

} } } } } }
