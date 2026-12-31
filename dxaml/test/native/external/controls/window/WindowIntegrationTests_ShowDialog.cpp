// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <WindowAutoCloser.h>
#include <microsoft.ui.xaml.window.h>
#include <wrl.h>
#include <memory>
#include <thread>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#ifdef MUX_PRERELEASE
namespace
{
    constexpr HRESULT c_invalidOperationHr = HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION);

    HWND GetHwnd(xaml::Window^ window)
    {
        Microsoft::WRL::ComPtr<IWindowNative> native;
        VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(window)->QueryInterface(IID_PPV_ARGS(&native)));
        VERIFY_IS_NOT_NULL(native.Get());
        HWND hwnd{};
        VERIFY_SUCCEEDED(native->get_WindowHandle(&hwnd));
        return hwnd;
    }

    template <typename TFunc>
    HRESULT CatchHResult(TFunc&& fn)
    {
        try
        {
            fn();
            return S_OK;
        }
        catch (Platform::Exception^ ex)
        {
            return ex->HResult;
        }
    }

    struct DialogCompletionState
    {
        std::shared_ptr<Event> completedEvent = std::make_shared<Event>();
        bool hasResult = false;
        bool resultValue = false;
        wf::AsyncStatus status = wf::AsyncStatus::Started;
    };

    std::shared_ptr<DialogCompletionState> AttachDialogCompletion(
        wf::IAsyncOperation<Platform::IBox<bool>^>^ op)
    {
        auto state = std::make_shared<DialogCompletionState>();
        op->Completed = ref new wf::AsyncOperationCompletedHandler<Platform::IBox<bool>^>(
            [state](wf::IAsyncOperation<Platform::IBox<bool>^>^ asyncInfo, wf::AsyncStatus asyncStatus)
            {
                state->status = asyncStatus;
                if (asyncStatus == wf::AsyncStatus::Completed)
                {
                    Platform::IBox<bool>^ res = asyncInfo->GetResults();
                    state->hasResult = (res != nullptr);
                    state->resultValue = (res != nullptr) ? res->Value : false;
                }
                state->completedEvent->Set();
            });
        return state;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

void WindowIntegrationTests::WindowOwnerGetSetAndWin32Owner()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        dialog.Attach(ref new xaml::Window());

        const HWND ownerHwnd = GetHwnd(owner.get());
        const HWND dialogHwnd = GetHwnd(dialog.get());

        VERIFY_IS_NULL(dialog->Owner);
        VERIFY_ARE_EQUAL(static_cast<HWND>(nullptr), ::GetWindow(dialogHwnd, GW_OWNER));

        dialog->Owner = owner.get();
        VERIFY_IS_TRUE(dialog->Owner == owner.get());
        VERIFY_ARE_EQUAL(ownerHwnd, ::GetWindow(dialogHwnd, GW_OWNER));

        dialog->Owner = nullptr;
        VERIFY_IS_NULL(dialog->Owner);
        VERIFY_ARE_EQUAL(static_cast<HWND>(nullptr), ::GetWindow(dialogHwnd, GW_OWNER));
    });
}

void WindowIntegrationTests::WindowOwnerValidationRejectsInvalidAndCircular()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser w1;
    WindowAutoCloser w2;
    WindowAutoCloser w3;

    RunOnUIThread([&]()
    {
        w1.Attach(ref new xaml::Window());
        w2.Attach(ref new xaml::Window());
        w3.Attach(ref new xaml::Window());

        // Self-ownership -> E_INVALIDARG
        VERIFY_ARE_EQUAL(E_INVALIDARG, CatchHResult([&]() { w1->Owner = w1.get(); }));
        VERIFY_IS_NULL(w1->Owner);

        // Direct cycle (w2 -> w1, then w1 -> w2) -> E_INVALIDARG
        w2->Owner = w1.get();
        VERIFY_ARE_EQUAL(E_INVALIDARG, CatchHResult([&]() { w1->Owner = w2.get(); }));
        VERIFY_IS_NULL(w1->Owner);

        // 3-node cycle (w3 -> w2 -> w1, then w1 -> w3) -> E_INVALIDARG
        w3->Owner = w2.get();
        VERIFY_ARE_EQUAL(E_INVALIDARG, CatchHResult([&]() { w1->Owner = w3.get(); }));
        VERIFY_IS_NULL(w1->Owner);

        // Closed owner -> E_INVALID_OPERATION
        xaml::Window^ closedWin = ref new xaml::Window();
        closedWin->Close();
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { w1->Owner = closedWin; }));

        // Setting Owner on a closed window -> E_INVALID_OPERATION
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { closedWin->Owner = w1.get(); }));

        // Deep owner chain: if Win32 SetWindowLongPtrW rejects an excessive owner depth,
        // put_Owner must return the Win32 error and leave logical Owner unchanged.
        std::vector<xaml::Window^> chain;
        bool hitNativeLimit = false;
        for (int i = 0; i < 60; ++i)
        {
            xaml::Window^ next = ref new xaml::Window();
            chain.push_back(next);
            if (i > 0)
            {
                const HRESULT hr = CatchHResult([&]() { next->Owner = chain[i - 1]; });
                if (FAILED(hr))
                {
                    hitNativeLimit = true;
                    VERIFY_IS_NULL(next->Owner);
                    VERIFY_ARE_EQUAL(static_cast<HWND>(nullptr), ::GetWindow(GetHwnd(next), GW_OWNER));
                    break;
                }
            }
        }
        // Clean up chain windows in reverse order.
        for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        {
            (*it)->Close();
        }
        LOG_OUTPUT(L"Deep owner chain hitNativeLimit=%d", hitNativeLimit ? 1 : 0);
    });
}

void WindowIntegrationTests::WindowShowDialogDisablesOwnerAndReturnsDialogResultTrue()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    struct SharedState
    {
        HWND ownerHwnd{};
        HWND dialogHwnd{};
        bool ownerDisabledWhileModal = false;
        bool dialogEnabledWhileModal = false;
        bool dialogVisibleWhileModal = false;
        bool dialogResultNullWhileModal = false;
        bool presenterIsModalWhileOpen = false;
        HRESULT setOwnerWhileModalHr = S_OK;
        HRESULT reentrantShowDialogHr = S_OK;
    };
    auto state = std::make_shared<SharedState>();
    std::shared_ptr<DialogCompletionState> completion;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        state->ownerHwnd = GetHwnd(owner.get());
        VERIFY_IS_TRUE(::IsWindowEnabled(state->ownerHwnd) != FALSE);

        dialog.Attach(ref new xaml::Window());
        state->dialogHwnd = GetHwnd(dialog.get());
        dialog->Owner = owner.get();

        auto op = dialog->ShowDialogAsync();
        completion = AttachDialogCompletion(op);

        state->ownerDisabledWhileModal = (::IsWindowEnabled(state->ownerHwnd) == FALSE);
        state->dialogEnabledWhileModal = (::IsWindowEnabled(state->dialogHwnd) != FALSE);
        state->dialogVisibleWhileModal = (::IsWindowVisible(state->dialogHwnd) != FALSE);
        state->dialogResultNullWhileModal = (dialog->DialogResult == nullptr);

        auto presenter = dynamic_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(dialog->AppWindow->Presenter);
        if (presenter != nullptr)
        {
            state->presenterIsModalWhileOpen = presenter->IsModal;
        }

        state->setOwnerWhileModalHr = CatchHResult([&]() { dialog->Owner = nullptr; });
        state->reentrantShowDialogHr = CatchHResult([&]() { dialog->ShowDialogAsync(); });

        dialog->DialogResult = ref new Platform::Box<bool>(true);
    });

    completion->completedEvent->WaitForDefault();

    VERIFY_IS_TRUE(state->ownerDisabledWhileModal);
    VERIFY_IS_TRUE(state->dialogEnabledWhileModal);
    VERIFY_IS_TRUE(state->dialogVisibleWhileModal);
    VERIFY_IS_TRUE(state->dialogResultNullWhileModal);
    VERIFY_IS_TRUE(state->presenterIsModalWhileOpen);
    VERIFY_ARE_EQUAL(c_invalidOperationHr, state->setOwnerWhileModalHr);
    VERIFY_ARE_EQUAL(c_invalidOperationHr, state->reentrantShowDialogHr);

    VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, completion->status);
    VERIFY_IS_TRUE(completion->hasResult);
    VERIFY_IS_TRUE(completion->resultValue);

    RunOnUIThread([&]()
    {
        // DialogResult remains readable after ShowDialogAsync closes the window.
        VERIFY_IS_NOT_NULL(dialog->DialogResult);
        VERIFY_IS_TRUE(dialog->DialogResult->Value);

        VERIFY_IS_FALSE(::IsWindow(state->dialogHwnd) != FALSE);
        VERIFY_IS_TRUE(::IsWindowEnabled(state->ownerHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogReturnsFalseOnCloseWithoutDialogResult()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    HWND ownerHwnd = nullptr;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        ownerHwnd = GetHwnd(owner.get());
    });

    // Case 1: Programmatic Close() without setting DialogResult -> returns false.
    {
        WindowAutoCloser dialog;
        std::shared_ptr<DialogCompletionState> completion;
        RunOnUIThread([&]()
        {
            dialog.Attach(ref new xaml::Window());
            dialog->Owner = owner.get();
            completion = AttachDialogCompletion(dialog->ShowDialogAsync());
            dialog->Close();
        });
        completion->completedEvent->WaitForDefault();
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dialog->DialogResult);
            VERIFY_IS_FALSE(dialog->DialogResult->Value);
            VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
        });
    }

    // Case 2: Posted WM_CLOSE without setting DialogResult -> returns false.
    {
        WindowAutoCloser dialog;
        std::shared_ptr<DialogCompletionState> completion;
        RunOnUIThread([&]()
        {
            dialog.Attach(ref new xaml::Window());
            const HWND dialogHwnd = GetHwnd(dialog.get());
            dialog->Owner = owner.get();
            completion = AttachDialogCompletion(dialog->ShowDialogAsync());
            ::PostMessageW(dialogHwnd, WM_CLOSE, 0, 0);
        });
        completion->completedEvent->WaitForDefault();
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(dialog->DialogResult);
            VERIFY_IS_FALSE(dialog->DialogResult->Value);
            VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
        });
    }

    // Case 3: Cross-thread SendMessageW(WM_CLOSE) -> completes cleanly without hanging.
    {
        WindowAutoCloser dialog;
        HWND dialogHwnd = nullptr;
        std::shared_ptr<DialogCompletionState> completion;
        RunOnUIThread([&]()
        {
            dialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(dialog.get());
            dialog->Owner = owner.get();
            completion = AttachDialogCompletion(dialog->ShowDialogAsync());
        });

        std::thread closerThread([dialogHwnd]()
        {
            ::SendMessageW(dialogHwnd, WM_CLOSE, 0, 0);
        });
        closerThread.join();

        completion->completedEvent->WaitForDefault();
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
        });
    }
}

void WindowIntegrationTests::WindowShowDialogDialogResultResetWhenCloseCanceled()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    struct SharedState
    {
        int closedCount = 0;
        bool dialogResultWasNullAfterCancel = false;
        HWND ownerHwnd{};
    };
    auto state = std::make_shared<SharedState>();
    std::shared_ptr<DialogCompletionState> completion;
    wf::EventRegistrationToken closedToken{};

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        state->ownerHwnd = GetHwnd(owner.get());

        dialog.Attach(ref new xaml::Window());
        dialog->Owner = owner.get();

        closedToken = dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
            [state](Platform::Object^, xaml::WindowEventArgs^ args)
            {
                ++state->closedCount;
                if (state->closedCount == 1)
                {
                    args->Handled = true;
                }
            });

        completion = AttachDialogCompletion(dialog->ShowDialogAsync());

        // First attempt: setting DialogResult = true triggers Close(), canceled by Closed handler.
        dialog->DialogResult = ref new Platform::Box<bool>(true);
        state->dialogResultWasNullAfterCancel = (dialog->DialogResult == nullptr);

        // Second attempt: closing via Close() (simulating X) must return false, NOT stale true.
        dialog->Close();
    });

    completion->completedEvent->WaitForDefault();
    VERIFY_ARE_EQUAL(2, state->closedCount);
    VERIFY_IS_TRUE(state->dialogResultWasNullAfterCancel);
    VERIFY_IS_TRUE(completion->hasResult);
    VERIFY_IS_FALSE(completion->resultValue);

    RunOnUIThread([&]()
    {
        VERIFY_IS_NOT_NULL(dialog->DialogResult);
        VERIFY_IS_FALSE(dialog->DialogResult->Value);
        VERIFY_IS_TRUE(::IsWindowEnabled(state->ownerHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogNestedDialogsPreserveOuterOwnerDisabled()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser mainWindow;
    WindowAutoCloser dialogA;
    WindowAutoCloser dialogB;

    struct SharedState
    {
        HWND mainHwnd{};
        HWND hwndA{};
        HWND hwndB{};
        bool mainDisabledDuringB = false;
        bool dialogADisabledDuringB = false;
        bool dialogBEnabledDuringB = false;
        bool dialogAReEnabledAfterB = false;
        bool mainStillDisabledAfterB = false;
    };
    auto state = std::make_shared<SharedState>();
    std::shared_ptr<DialogCompletionState> completionA;
    std::shared_ptr<DialogCompletionState> completionB;

    RunOnUIThread([&]()
    {
        mainWindow.Attach(ref new xaml::Window());
        mainWindow->Activate();
        state->mainHwnd = GetHwnd(mainWindow.get());

        dialogA.Attach(ref new xaml::Window());
        state->hwndA = GetHwnd(dialogA.get());
        dialogA->Owner = mainWindow.get();
        completionA = AttachDialogCompletion(dialogA->ShowDialogAsync());

        dialogB.Attach(ref new xaml::Window());
        state->hwndB = GetHwnd(dialogB.get());
        dialogB->Owner = dialogA.get();
        completionB = AttachDialogCompletion(dialogB->ShowDialogAsync());

        state->mainDisabledDuringB = (::IsWindowEnabled(state->mainHwnd) == FALSE);
        state->dialogADisabledDuringB = (::IsWindowEnabled(state->hwndA) == FALSE);
        state->dialogBEnabledDuringB = (::IsWindowEnabled(state->hwndB) != FALSE);

        dialogB->DialogResult = ref new Platform::Box<bool>(true);
    });

    completionB->completedEvent->WaitForDefault();
    VERIFY_IS_TRUE(completionB->hasResult);
    VERIFY_IS_TRUE(completionB->resultValue);

    RunOnUIThread([&]()
    {
        // After DialogB closes, DialogA must be re-enabled while MainWindow stays disabled.
        state->dialogAReEnabledAfterB = (::IsWindowEnabled(state->hwndA) != FALSE);
        state->mainStillDisabledAfterB = (::IsWindowEnabled(state->mainHwnd) == FALSE);

        dialogA->DialogResult = ref new Platform::Box<bool>(false);
    });

    completionA->completedEvent->WaitForDefault();

    VERIFY_IS_TRUE(state->mainDisabledDuringB);
    VERIFY_IS_TRUE(state->dialogADisabledDuringB);
    VERIFY_IS_TRUE(state->dialogBEnabledDuringB);
    VERIFY_IS_TRUE(state->dialogAReEnabledAfterB);
    VERIFY_IS_TRUE(state->mainStillDisabledAfterB);
    VERIFY_IS_TRUE(completionA->hasResult);
    VERIFY_IS_FALSE(completionA->resultValue);

    RunOnUIThread([&]()
    {
        VERIFY_IS_TRUE(::IsWindowEnabled(state->mainHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogUnownedModalWorksAndRestoresThreadWindow()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser mainWindow;
    WindowAutoCloser dialog;

    HWND mainHwnd = nullptr;
    bool mainDisabledWhileModal = false;
    std::shared_ptr<DialogCompletionState> completion;

    RunOnUIThread([&]()
    {
        mainWindow.Attach(ref new xaml::Window());
        mainWindow->Activate();
        mainHwnd = GetHwnd(mainWindow.get());

        dialog.Attach(ref new xaml::Window());
        completion = AttachDialogCompletion(dialog->ShowDialogAsync());

        mainDisabledWhileModal = (::IsWindowEnabled(mainHwnd) == FALSE);
        dialog->DialogResult = ref new Platform::Box<bool>(true);
    });

    completion->completedEvent->WaitForDefault();
    VERIFY_IS_TRUE(mainDisabledWhileModal);
    VERIFY_IS_TRUE(completion->hasResult);
    VERIFY_IS_TRUE(completion->resultValue);

    RunOnUIThread([&]()
    {
        VERIFY_IS_NULL(dialog->Owner);
        VERIFY_IS_TRUE(::IsWindowEnabled(mainHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowDialogResultAndShowDialogInvalidStates()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser window;
    WindowAutoCloser dialog;
    std::shared_ptr<DialogCompletionState> completion;

    RunOnUIThread([&]()
    {
        // Default DialogResult is null; setting before ShowDialogAsync -> E_INVALID_OPERATION.
        window.Attach(ref new xaml::Window());
        VERIFY_IS_NULL(window->DialogResult);
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            window->DialogResult = ref new Platform::Box<bool>(true);
        }));

        // Calling ShowDialogAsync on an already visible window -> E_INVALID_OPERATION.
        window->Activate();
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            window->ShowDialogAsync();
        }));

        // Calling ShowDialogAsync on a closed window -> E_INVALID_OPERATION.
        window->Close();
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            window->ShowDialogAsync();
        }));

        // Setting DialogResult after ShowDialogAsync completes -> E_INVALID_OPERATION, reading still succeeds.
        dialog.Attach(ref new xaml::Window());
        completion = AttachDialogCompletion(dialog->ShowDialogAsync());
        dialog->DialogResult = ref new Platform::Box<bool>(true);
    });

    completion->completedEvent->WaitForDefault();
    VERIFY_IS_TRUE(completion->hasResult);
    VERIFY_IS_TRUE(completion->resultValue);

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            dialog->DialogResult = ref new Platform::Box<bool>(false);
        }));
        VERIFY_IS_NOT_NULL(dialog->DialogResult);
        VERIFY_IS_TRUE(dialog->DialogResult->Value);
    });
}

void WindowIntegrationTests::WindowShowDialogOwnerCloseTearsDownOwnedDialog()
{
    TestCleanupWrapper cleanup;

    // Case 1: Explicit Owner closed while modal dialog is open.
    {
        WindowAutoCloser owner;
        WindowAutoCloser dialog;
        auto closedFired = std::make_shared<bool>(false);
        HWND dialogHwnd = nullptr;
        std::shared_ptr<DialogCompletionState> completion;

        RunOnUIThread([&]()
        {
            owner.Attach(ref new xaml::Window());
            owner->Activate();

            dialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(dialog.get());
            dialog->Owner = owner.get();
            dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [closedFired](Platform::Object^, xaml::WindowEventArgs^)
                {
                    *closedFired = true;
                });

            completion = AttachDialogCompletion(dialog->ShowDialogAsync());
            owner->Close();
        });

        completion->completedEvent->WaitForDefault();
        VERIFY_IS_TRUE(*closedFired);
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
        });
    }

    // Case 2: Transient modal owner (Owner == nullptr) closed while modal dialog is open.
    {
        WindowAutoCloser owner;
        WindowAutoCloser dialog;
        auto closedFired = std::make_shared<bool>(false);
        HWND dialogHwnd = nullptr;
        std::shared_ptr<DialogCompletionState> completion;

        RunOnUIThread([&]()
        {
            owner.Attach(ref new xaml::Window());
            owner->Activate();

            dialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(dialog.get());
            dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [closedFired](Platform::Object^, xaml::WindowEventArgs^)
                {
                    *closedFired = true;
                });

            completion = AttachDialogCompletion(dialog->ShowDialogAsync());
            owner->Close();
        });

        completion->completedEvent->WaitForDefault();
        VERIFY_IS_TRUE(*closedFired);
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
        });
    }
}

void WindowIntegrationTests::WindowShowDialogHideEndsModalAndUnblocksOwner()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;
    HWND ownerHwnd = nullptr;
    std::shared_ptr<DialogCompletionState> completion;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        ownerHwnd = GetHwnd(owner.get());

        dialog.Attach(ref new xaml::Window());
        dialog->Owner = owner.get();
        completion = AttachDialogCompletion(dialog->ShowDialogAsync());

        VERIFY_IS_FALSE(::IsWindowEnabled(ownerHwnd) != FALSE);

        // Hiding the modal dialog via AppWindow.Hide() must end modal state and unblock owner.
        dialog->AppWindow->Hide();
    });

    completion->completedEvent->WaitForDefault();
    VERIFY_IS_TRUE(completion->hasResult);
    VERIFY_IS_FALSE(completion->resultValue);

    RunOnUIThread([&]()
    {
        VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
        auto presenter = dynamic_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(dialog->AppWindow->Presenter);
        if (presenter != nullptr)
        {
            VERIFY_IS_FALSE(presenter->IsModal);
        }
    });
}

    void SendLeftClickAtScreenPoint(POINT screenPt)
    {
        ::SetCursorPos(screenPt.x, screenPt.y);
        INPUT inputs[2] = {};
        inputs[0].type = INPUT_MOUSE;
        inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inputs[1].type = INPUT_MOUSE;
        inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        VERIFY_ARE_EQUAL(static_cast<UINT>(2), ::SendInput(2, inputs, sizeof(INPUT)));
    }

    POINT GetElementCenterScreenPoint(HWND windowHwnd, xaml::FrameworkElement^ element)
    {
        auto transform = element->TransformToVisual(nullptr);
        auto topLeft = transform->TransformPoint(wf::Point(0.0f, 0.0f));
        const double scale = static_cast<double>(::GetDpiForWindow(windowHwnd)) / 96.0;
        POINT pt{};
        pt.x = static_cast<LONG>((topLeft.X + element->ActualWidth * 0.5) * scale);
        pt.y = static_cast<LONG>((topLeft.Y + element->ActualHeight * 0.5) * scale);
        VERIFY_IS_TRUE(::ClientToScreen(windowHwnd, &pt) != FALSE);
        return pt;
    }

void WindowIntegrationTests::WindowShowDialogReleasesPointerCaptureForFirstClick()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    struct SharedState
    {
        std::shared_ptr<Event> dialogShown = std::make_shared<Event>();
        std::shared_ptr<DialogCompletionState> completion;
        int okClickCount = 0;
        bool openBtnCaptureLost = false;
        HWND ownerHwnd{};
        HWND dialogHwnd{};
        xaml_controls::Button^ openButton = nullptr;
        xaml_controls::Button^ okButton = nullptr;
    };
    auto state = std::make_shared<SharedState>();

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        state->ownerHwnd = GetHwnd(owner.get());
        owner->AppWindow->MoveAndResize({ 120, 120, 420, 300 });

        auto openBtn = ref new xaml_controls::Button();
        openBtn->Content = L"Open Modal";
        openBtn->Width = 220;
        openBtn->Height = 80;
        openBtn->HorizontalAlignment = xaml::HorizontalAlignment::Center;
        openBtn->VerticalAlignment = xaml::VerticalAlignment::Center;
        state->openButton = openBtn;

        auto ownerGrid = ref new xaml_controls::Grid();
        ownerGrid->Children->Append(openBtn);
        owner->Content = ownerGrid;

        dialog.Attach(ref new xaml::Window());
        state->dialogHwnd = GetHwnd(dialog.get());
        dialog->AppWindow->MoveAndResize({ 160, 160, 340, 220 });
        dialog->Owner = owner.get();

        auto okBtn = ref new xaml_controls::Button();
        okBtn->Content = L"OK";
        okBtn->Width = 220;
        okBtn->Height = 80;
        okBtn->HorizontalAlignment = xaml::HorizontalAlignment::Center;
        okBtn->VerticalAlignment = xaml::VerticalAlignment::Center;
        state->okButton = okBtn;

        auto dialogWin = dialog.get();
        okBtn->Click += ref new xaml::RoutedEventHandler([state, dialogWin](Platform::Object^, xaml::RoutedEventArgs^)
        {
            ++state->okClickCount;
            dialogWin->DialogResult = ref new Platform::Box<bool>(true);
        });

        auto dialogGrid = ref new xaml_controls::Grid();
        dialogGrid->Children->Append(okBtn);
        dialog->Content = dialogGrid;

        openBtn->PointerCaptureLost += ref new xaml_input::PointerEventHandler(
            [state](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                state->openBtnCaptureLost = true;
            });

        // Open the modal dialog from openBtn->Click (which fires inside ButtonBase::OnPointerReleased
        // while openBtn still holds XAML pointer capture).
        openBtn->Click += ref new xaml::RoutedEventHandler(
            [state, dialogWin](Platform::Object^, xaml::RoutedEventArgs^)
            {
                if (!state->completion)
                {
                    state->completion = AttachDialogCompletion(dialogWin->ShowDialogAsync());
                    state->dialogShown->Set();
                }
            });

        owner->Activate();
        ::SetForegroundWindow(state->ownerHwnd);
    });

    TestServices::WindowHelper->WaitForIdle();

    POINT openPt{};
    RunOnUIThread([&]()
    {
        openPt = GetElementCenterScreenPoint(state->ownerHwnd, state->openButton);
    });

    // Click the open button on the owner window (acquires XAML pointer capture and calls ShowDialogAsync).
    SendLeftClickAtScreenPoint(openPt);
    state->dialogShown->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();

    POINT okPt{};
    RunOnUIThread([&]()
    {
        ::SetForegroundWindow(state->dialogHwnd);
        okPt = GetElementCenterScreenPoint(state->dialogHwnd, state->okButton);
    });

    // Single click on OK inside the dialog — must succeed on the VERY FIRST click.
    SendLeftClickAtScreenPoint(okPt);
    state->completion->completedEvent->WaitForDefault();

    VERIFY_IS_TRUE(state->openBtnCaptureLost);
    VERIFY_ARE_EQUAL(1, state->okClickCount);
    VERIFY_IS_TRUE(state->completion->hasResult);
    VERIFY_IS_TRUE(state->completion->resultValue);
}

void WindowIntegrationTests::WindowShowDialogCompletedHandlerCanCloseOwnerCleanly()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    struct SharedState
    {
        std::shared_ptr<Event> completedEvent = std::make_shared<Event>();
        HWND ownerHwnd{};
        HWND dialogHwnd{};
        bool dialogDestroyedBeforeCompleted = false;
        bool ownerClosedInsideCompleted = false;
        bool hasResult = false;
        bool resultValue = false;
    };
    auto state = std::make_shared<SharedState>();

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        state->ownerHwnd = GetHwnd(owner.get());

        dialog.Attach(ref new xaml::Window());
        state->dialogHwnd = GetHwnd(dialog.get());
        dialog->Owner = owner.get();

        auto ownerWin = owner.get();
        auto op = dialog->ShowDialogAsync();
        op->Completed = ref new wf::AsyncOperationCompletedHandler<Platform::IBox<bool>^>(
            [state, ownerWin](wf::IAsyncOperation<Platform::IBox<bool>^>^ asyncInfo, wf::AsyncStatus asyncStatus)
            {
                if (asyncStatus == wf::AsyncStatus::Completed)
                {
                    Platform::IBox<bool>^ res = asyncInfo->GetResults();
                    state->hasResult = (res != nullptr);
                    state->resultValue = (res != nullptr) ? res->Value : false;
                }
                // ShowDialogAsync must complete AFTER Shutdown() has already destroyed the dialog HWND.
                state->dialogDestroyedBeforeCompleted = (::IsWindow(state->dialogHwnd) == FALSE);
                ownerWin->Close();
                state->ownerClosedInsideCompleted = (::IsWindow(state->ownerHwnd) == FALSE);
                state->completedEvent->Set();
            });

        dialog->DialogResult = ref new Platform::Box<bool>(true);
    });

    state->completedEvent->WaitForDefault();

    VERIFY_IS_TRUE(state->hasResult);
    VERIFY_IS_TRUE(state->resultValue);
    VERIFY_IS_TRUE(state->dialogDestroyedBeforeCompleted);
    VERIFY_IS_TRUE(state->ownerClosedInsideCompleted);

    RunOnUIThread([&]()
    {
        VERIFY_IS_FALSE(::IsWindow(state->dialogHwnd) != FALSE);
        VERIFY_IS_FALSE(::IsWindow(state->ownerHwnd) != FALSE);
        // Both windows are closed and unregistered cleanly.
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { owner->Activate(); }));
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { dialog->Activate(); }));
    });
}

void WindowIntegrationTests::WindowShowDialogSharedOwnerStaysDisabledUntilLastDialogCloses()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog1;
    WindowAutoCloser dialog2;

    HWND ownerHwnd = nullptr;
    std::shared_ptr<DialogCompletionState> completion1;
    std::shared_ptr<DialogCompletionState> completion2;
    bool ownerDisabledWhileBothOpen = false;
    bool ownerStillDisabledAfterFirstCloses = false;
    bool ownerEnabledAfterSecondCloses = false;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        ownerHwnd = GetHwnd(owner.get());

        dialog1.Attach(ref new xaml::Window());
        dialog1->Owner = owner.get();
        completion1 = AttachDialogCompletion(dialog1->ShowDialogAsync());

        dialog2.Attach(ref new xaml::Window());
        dialog2->Owner = owner.get();
        completion2 = AttachDialogCompletion(dialog2->ShowDialogAsync());

        ownerDisabledWhileBothOpen = (::IsWindowEnabled(ownerHwnd) == FALSE);

        // Close dialog1 FIRST while dialog2 is still modal on the same owner.
        dialog1->DialogResult = ref new Platform::Box<bool>(true);
    });

    completion1->completedEvent->WaitForDefault();
    VERIFY_IS_TRUE(completion1->hasResult);
    VERIFY_IS_TRUE(completion1->resultValue);

    RunOnUIThread([&]()
    {
        ownerStillDisabledAfterFirstCloses = (::IsWindowEnabled(ownerHwnd) == FALSE);

        // Now close dialog2 — owner's modal disable count drops to 0 and owner re-enables.
        dialog2->DialogResult = ref new Platform::Box<bool>(false);
    });

    completion2->completedEvent->WaitForDefault();
    VERIFY_IS_TRUE(completion2->hasResult);
    VERIFY_IS_FALSE(completion2->resultValue);

    RunOnUIThread([&]()
    {
        ownerEnabledAfterSecondCloses = (::IsWindowEnabled(ownerHwnd) != FALSE);
    });

    VERIFY_IS_TRUE(ownerDisabledWhileBothOpen);
    VERIFY_IS_TRUE(ownerStillDisabledAfterFirstCloses);
    VERIFY_IS_TRUE(ownerEnabledAfterSecondCloses);
}

void WindowIntegrationTests::WindowShowDialogOwnedWindowVetoAbortsOwnerClose()
{
    TestCleanupWrapper cleanup;

    // Case 1: Owner vetoes close (Closed Handled=true) -> owned modal dialog and non-modal owned
    // window must remain open and untouched (no destruction, no DialogResult coercion).
    {
        WindowAutoCloser owner;
        WindowAutoCloser modalDialog;
        WindowAutoCloser ownedTool;

        auto vetoOwnerClose = std::make_shared<bool>(true);
        auto ownerClosedCount = std::make_shared<int>(0);
        auto dialogClosedCount = std::make_shared<int>(0);
        auto toolClosedCount = std::make_shared<int>(0);
        HWND ownerHwnd = nullptr;
        HWND dialogHwnd = nullptr;
        HWND toolHwnd = nullptr;
        std::shared_ptr<DialogCompletionState> completion;

        RunOnUIThread([&]()
        {
            owner.Attach(ref new xaml::Window());
            owner->Activate();
            ownerHwnd = GetHwnd(owner.get());
            owner->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [vetoOwnerClose, ownerClosedCount](Platform::Object^, xaml::WindowEventArgs^ args)
                {
                    ++(*ownerClosedCount);
                    if (*vetoOwnerClose)
                    {
                        args->Handled = true;
                    }
                });

            ownedTool.Attach(ref new xaml::Window());
            toolHwnd = GetHwnd(ownedTool.get());
            ownedTool->Owner = owner.get();
            ownedTool->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [toolClosedCount](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++(*toolClosedCount);
                });
            ownedTool->Activate();

            modalDialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(modalDialog.get());
            modalDialog->Owner = owner.get();
            modalDialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [dialogClosedCount](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++(*dialogClosedCount);
                });

            completion = AttachDialogCompletion(modalDialog->ShowDialogAsync());

            // Owner vetoes close -> owned windows must NOT be closed or coerced.
            owner->Close();

            VERIFY_ARE_EQUAL(1, *ownerClosedCount);
            VERIFY_ARE_EQUAL(0, *dialogClosedCount);
            VERIFY_ARE_EQUAL(0, *toolClosedCount);
            VERIFY_IS_TRUE(::IsWindow(ownerHwnd) != FALSE);
            VERIFY_IS_TRUE(::IsWindow(dialogHwnd) != FALSE);
            VERIFY_IS_TRUE(::IsWindow(toolHwnd) != FALSE);
            VERIFY_IS_NULL(modalDialog->DialogResult);
            VERIFY_IS_FALSE(::IsWindowEnabled(ownerHwnd) != FALSE);

            // Allow owner to close -> both owned windows close cleanly.
            *vetoOwnerClose = false;
            owner->Close();
        });

        completion->completedEvent->WaitForDefault();
        VERIFY_ARE_EQUAL(2, *ownerClosedCount);
        VERIFY_ARE_EQUAL(1, *dialogClosedCount);
        VERIFY_ARE_EQUAL(1, *toolClosedCount);
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(::IsWindow(ownerHwnd) != FALSE);
            VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
            VERIFY_IS_FALSE(::IsWindow(toolHwnd) != FALSE);
        });
    }

    // Case 2: Owner commits to close (Handled=false) while owned dialog vetoes close (Handled=true) ->
    // owner closes cleanly, vetoing dialog is detached (Owner == null, GW_OWNER == nullptr), stays alive,
    // and unregisters cleanly when it later closes.
    {
        WindowAutoCloser owner;
        WindowAutoCloser dialog;

        auto vetoDialogClose = std::make_shared<bool>(true);
        auto dialogClosedCount = std::make_shared<int>(0);
        auto ownerClosedCount = std::make_shared<int>(0);
        HWND ownerHwnd = nullptr;
        HWND dialogHwnd = nullptr;
        std::shared_ptr<DialogCompletionState> completion;

        RunOnUIThread([&]()
        {
            owner.Attach(ref new xaml::Window());
            owner->Activate();
            ownerHwnd = GetHwnd(owner.get());
            owner->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [ownerClosedCount](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ++(*ownerClosedCount);
                });

            dialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(dialog.get());
            dialog->Owner = owner.get();
            dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [vetoDialogClose, dialogClosedCount](Platform::Object^, xaml::WindowEventArgs^ args)
                {
                    ++(*dialogClosedCount);
                    if (*vetoDialogClose)
                    {
                        args->Handled = true;
                    }
                });

            completion = AttachDialogCompletion(dialog->ShowDialogAsync());

            // Owner commits to closing while dialog vetoes.
            owner->Close();
        });

        completion->completedEvent->WaitForDefault();
        VERIFY_ARE_EQUAL(1, *ownerClosedCount);
        VERIFY_ARE_EQUAL(1, *dialogClosedCount);
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);

        RunOnUIThread([&]()
        {
            // Owner closed cleanly; detached dialog remains alive and unowned.
            VERIFY_IS_FALSE(::IsWindow(ownerHwnd) != FALSE);
            VERIFY_IS_TRUE(::IsWindow(dialogHwnd) != FALSE);
            VERIFY_IS_NULL(dialog->Owner);
            VERIFY_ARE_EQUAL(static_cast<HWND>(nullptr), ::GetWindow(dialogHwnd, GW_OWNER));

            // Now allow detached dialog to close and verify clean teardown.
            *vetoDialogClose = false;
            dialog->Close();
            VERIFY_ARE_EQUAL(2, *dialogClosedCount);
            VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
            VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { dialog->Activate(); }));
        });
    }

    // Case 3: Interop GW_OWNER (not set via experimental Window.Owner) must NOT be intercepted.
    RunOnUIThread([&]()
    {
        WindowAutoCloser interopOwner;
        WindowAutoCloser interopChild;
        interopOwner.Attach(ref new xaml::Window());
        interopOwner->Activate();
        const HWND interopOwnerHwnd = GetHwnd(interopOwner.get());

        interopChild.Attach(ref new xaml::Window());
        const HWND interopChildHwnd = GetHwnd(interopChild.get());
        ::SetWindowLongPtrW(interopChildHwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(interopOwnerHwnd));

        auto interopChildClosedCount = std::make_shared<int>(0);
        interopChild->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
            [interopChildClosedCount](Platform::Object^, xaml::WindowEventArgs^ args)
            {
                ++(*interopChildClosedCount);
                args->Handled = true;
            });

        interopOwner->Close();
        VERIFY_ARE_EQUAL(0, *interopChildClosedCount);
        VERIFY_IS_FALSE(::IsWindow(interopOwnerHwnd) != FALSE);
        VERIFY_IS_FALSE(::IsWindow(interopChildHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogUnexpectedNativeDestroyUnregistersCleanly()
{
    TestCleanupWrapper cleanup;

    // Case 1: Unexpected native DestroyWindow on owner with NO event handlers registered on owner or dialog.
    {
        WindowAutoCloser owner;
        WindowAutoCloser dialog;
        HWND ownerHwnd = nullptr;
        HWND dialogHwnd = nullptr;
        std::shared_ptr<DialogCompletionState> completion;

        RunOnUIThread([&]()
        {
            owner.Attach(ref new xaml::Window());
            owner->Activate();
            ownerHwnd = GetHwnd(owner.get());

            dialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(dialog.get());
            dialog->Owner = owner.get();
            completion = AttachDialogCompletion(dialog->ShowDialogAsync());

            VERIFY_IS_TRUE(::DestroyWindow(ownerHwnd) != FALSE);
        });

        completion->completedEvent->WaitForDefault();
        VERIFY_IS_TRUE(completion->hasResult);
        VERIFY_IS_FALSE(completion->resultValue);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(::IsWindow(ownerHwnd) != FALSE);
            VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
            VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { owner->Activate(); }));
            VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { dialog->Activate(); }));
        });
    }

    // Case 2: Native DestroyWindow triggered reentrantly from inside Window.Closed must not UAF or deref null DWXS.
    {
        WindowAutoCloser win;
        HWND winHwnd = nullptr;
        RunOnUIThread([&]()
        {
            win.Attach(ref new xaml::Window());
            win->Activate();
            winHwnd = GetHwnd(win.get());
            win->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [winHwnd](Platform::Object^, xaml::WindowEventArgs^)
                {
                    ::DestroyWindow(winHwnd);
                });
            win->Close();
            VERIFY_IS_FALSE(::IsWindow(winHwnd) != FALSE);
            VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]() { win->Activate(); }));
        });
    }
}

void WindowIntegrationTests::WindowShowDialogChildClosedCanCloseOwner()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    HWND ownerHwnd = nullptr;
    HWND dialogHwnd = nullptr;
    std::shared_ptr<DialogCompletionState> completion;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        ownerHwnd = GetHwnd(owner.get());

        dialog.Attach(ref new xaml::Window());
        dialogHwnd = GetHwnd(dialog.get());
        dialog->Owner = owner.get();

        auto ownerWin = owner.get();
        dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
            [ownerWin](Platform::Object^, xaml::WindowEventArgs^)
            {
                ownerWin->Close();
            });

        completion = AttachDialogCompletion(dialog->ShowDialogAsync());
        dialog->DialogResult = ref new Platform::Box<bool>(true);
    });

    completion->completedEvent->WaitForDefault();
    VERIFY_IS_TRUE(completion->hasResult);
    VERIFY_IS_TRUE(completion->resultValue);

    RunOnUIThread([&]()
    {
        VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
        VERIFY_IS_FALSE(::IsWindow(ownerHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogOffThreadCancelAndVetoedCloseUnblocksOwner()
{
    TestCleanupWrapper cleanup;

    // Case 1: Off-thread Cancel() closes the dialog and re-enables the owner cleanly.
    {
        WindowAutoCloser owner;
        WindowAutoCloser dialog;
        HWND ownerHwnd = nullptr;
        HWND dialogHwnd = nullptr;
        wf::IAsyncOperation<Platform::IBox<bool>^>^ op = nullptr;
        std::shared_ptr<DialogCompletionState> completion;

        RunOnUIThread([&]()
        {
            owner.Attach(ref new xaml::Window());
            owner->Activate();
            ownerHwnd = GetHwnd(owner.get());

            dialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(dialog.get());
            dialog->Owner = owner.get();
            op = dialog->ShowDialogAsync();
            completion = AttachDialogCompletion(op);
            VERIFY_IS_FALSE(::IsWindowEnabled(ownerHwnd) != FALSE);
        });

        std::thread cancelThread([op]() { op->Cancel(); });
        cancelThread.join();

        completion->completedEvent->WaitForDefault();
        VERIFY_ARE_EQUAL(wf::AsyncStatus::Canceled, completion->status);

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
            VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
        });
    }

    // Case 2: Off-thread Cancel() when dialog's Closed handler vetoes Close() still ends modal state and unblocks owner.
    {
        WindowAutoCloser owner;
        WindowAutoCloser dialog;
        HWND ownerHwnd = nullptr;
        HWND dialogHwnd = nullptr;
        wf::IAsyncOperation<Platform::IBox<bool>^>^ op = nullptr;
        std::shared_ptr<DialogCompletionState> completion;
        auto allowClose = std::make_shared<bool>(false);

        RunOnUIThread([&]()
        {
            owner.Attach(ref new xaml::Window());
            owner->Activate();
            ownerHwnd = GetHwnd(owner.get());

            dialog.Attach(ref new xaml::Window());
            dialogHwnd = GetHwnd(dialog.get());
            dialog->Owner = owner.get();
            dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
                [allowClose](Platform::Object^, xaml::WindowEventArgs^ args)
                {
                    if (!(*allowClose))
                    {
                        args->Handled = true;
                    }
                });

            op = dialog->ShowDialogAsync();
            completion = AttachDialogCompletion(op);
            VERIFY_IS_FALSE(::IsWindowEnabled(ownerHwnd) != FALSE);
        });

        std::thread cancelThread([op]() { op->Cancel(); });
        cancelThread.join();

        completion->completedEvent->WaitForDefault();
        VERIFY_ARE_EQUAL(wf::AsyncStatus::Canceled, completion->status);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(::IsWindow(dialogHwnd) != FALSE);
            VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
            auto presenter = dynamic_cast<Microsoft::UI::Windowing::OverlappedPresenter^>(dialog->AppWindow->Presenter);
            if (presenter != nullptr)
            {
                VERIFY_IS_FALSE(presenter->IsModal);
            }
            *allowClose = true;
        });
    }
}

void WindowIntegrationTests::WindowShowDialogCancelDuringActiveCloseCompletesAfterShutdown()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    struct SharedState
    {
        std::shared_ptr<Event> completedEvent = std::make_shared<Event>();
        HWND ownerHwnd{};
        HWND dialogHwnd{};
        bool completedDuringClosed = false;
        bool dialogDestroyedBeforeCompleted = false;
        bool ownerClosedInsideCompleted = false;
        wf::AsyncStatus status = wf::AsyncStatus::Started;
    };
    auto state = std::make_shared<SharedState>();

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        state->ownerHwnd = GetHwnd(owner.get());

        dialog.Attach(ref new xaml::Window());
        state->dialogHwnd = GetHwnd(dialog.get());
        dialog->Owner = owner.get();

        auto ownerWin = owner.get();
        auto op = dialog->ShowDialogAsync();
        op->Completed = ref new wf::AsyncOperationCompletedHandler<Platform::IBox<bool>^>(
            [state, ownerWin](wf::IAsyncOperation<Platform::IBox<bool>^>^, wf::AsyncStatus asyncStatus)
            {
                state->status = asyncStatus;
                state->dialogDestroyedBeforeCompleted = (::IsWindow(state->dialogHwnd) == FALSE);
                ownerWin->Close();
                state->ownerClosedInsideCompleted = (::IsWindow(state->ownerHwnd) == FALSE);
                state->completedEvent->Set();
            });

        dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
            [state, op](Platform::Object^, xaml::WindowEventArgs^)
            {
                // Call Cancel() while CloseImpl() is active (m_bIsClosing == true).
                // Completed must NOT fire inline before Shutdown() runs.
                op->Cancel();
                state->completedDuringClosed = (state->status != wf::AsyncStatus::Started);
            });

        dialog->Close();
    });

    state->completedEvent->WaitForDefault();

    VERIFY_IS_FALSE(state->completedDuringClosed);
    VERIFY_ARE_EQUAL(wf::AsyncStatus::Canceled, state->status);
    VERIFY_IS_TRUE(state->dialogDestroyedBeforeCompleted);
    VERIFY_IS_TRUE(state->ownerClosedInsideCompleted);

    RunOnUIThread([&]()
    {
        VERIFY_IS_FALSE(::IsWindow(state->dialogHwnd) != FALSE);
        VERIFY_IS_FALSE(::IsWindow(state->ownerHwnd) != FALSE);
    });
}

} } } } } }
#endif // MUX_PRERELEASE
