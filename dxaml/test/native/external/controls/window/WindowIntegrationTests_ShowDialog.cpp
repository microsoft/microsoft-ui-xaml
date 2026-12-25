// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <WindowAutoCloser.h>
#include <SafeEventRegistration.h>
#include <microsoft.ui.xaml.window.h>
#include <wrl.h>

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
    });
}

void WindowIntegrationTests::WindowShowDialogDisablesOwnerAndReturnsDialogResultTrue()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        const HWND ownerHwnd = GetHwnd(owner.get());
        VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);

        dialog.Attach(ref new xaml::Window());
        const HWND dialogHwnd = GetHwnd(dialog.get());
        dialog->Owner = owner.get();

        bool callbackRan = false;
        bool ownerDisabledWhileModal = false;
        bool dialogEnabledWhileModal = false;
        bool dialogVisibleWhileModal = false;
        bool dialogResultNullWhileModal = false;
        HRESULT setOwnerWhileModalHr = S_OK;
        HRESULT reentrantShowDialogHr = S_OK;

        auto dq = dialog->DispatcherQueue;
        VERIFY_IS_NOT_NULL(dq);
        VERIFY_IS_TRUE(dq->TryEnqueue(ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
        {
            callbackRan = true;
            ownerDisabledWhileModal = (::IsWindowEnabled(ownerHwnd) == FALSE);
            dialogEnabledWhileModal = (::IsWindowEnabled(dialogHwnd) != FALSE);
            dialogVisibleWhileModal = (::IsWindowVisible(dialogHwnd) != FALSE);
            dialogResultNullWhileModal = (dialog->DialogResult == nullptr);
            setOwnerWhileModalHr = CatchHResult([&]() { dialog->Owner = nullptr; });
            reentrantShowDialogHr = CatchHResult([&]() { dialog->ShowDialog(); });
            dialog->DialogResult = ref new Platform::Box<bool>(true);
        })));

        Platform::IBox<bool>^ result = dialog->ShowDialog();

        VERIFY_IS_TRUE(callbackRan);
        VERIFY_IS_TRUE(ownerDisabledWhileModal);
        VERIFY_IS_TRUE(dialogEnabledWhileModal);
        VERIFY_IS_TRUE(dialogVisibleWhileModal);
        VERIFY_IS_TRUE(dialogResultNullWhileModal);
        VERIFY_ARE_EQUAL(c_invalidOperationHr, setOwnerWhileModalHr);
        VERIFY_ARE_EQUAL(c_invalidOperationHr, reentrantShowDialogHr);

        VERIFY_IS_NOT_NULL(result);
        VERIFY_IS_TRUE(result->Value);

        // DialogResult remains readable after ShowDialog closes the window.
        VERIFY_IS_NOT_NULL(dialog->DialogResult);
        VERIFY_IS_TRUE(dialog->DialogResult->Value);

        VERIFY_IS_FALSE(::IsWindow(dialogHwnd) != FALSE);
        VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogReturnsFalseOnCloseWithoutDialogResult()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        const HWND ownerHwnd = GetHwnd(owner.get());

        // Case 1: Programmatic Close() without setting DialogResult -> returns false.
        {
            xaml::Window^ dialog = ref new xaml::Window();
            dialog->Owner = owner.get();

            VERIFY_IS_TRUE(dialog->DispatcherQueue->TryEnqueue(
                ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
                {
                    dialog->Close();
                })));

            Platform::IBox<bool>^ result = dialog->ShowDialog();
            VERIFY_IS_NOT_NULL(result);
            VERIFY_IS_FALSE(result->Value);
            VERIFY_IS_NOT_NULL(dialog->DialogResult);
            VERIFY_IS_FALSE(dialog->DialogResult->Value);
            VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
        }

        // Case 2: Native WM_CLOSE (simulating clicking X) without setting DialogResult -> returns false.
        {
            xaml::Window^ dialog = ref new xaml::Window();
            const HWND dialogHwnd = GetHwnd(dialog);
            dialog->Owner = owner.get();

            VERIFY_IS_TRUE(dialog->DispatcherQueue->TryEnqueue(
                ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
                {
                    ::PostMessageW(dialogHwnd, WM_CLOSE, 0, 0);
                })));

            Platform::IBox<bool>^ result = dialog->ShowDialog();
            VERIFY_IS_NOT_NULL(result);
            VERIFY_IS_FALSE(result->Value);
            VERIFY_IS_NOT_NULL(dialog->DialogResult);
            VERIFY_IS_FALSE(dialog->DialogResult->Value);
            VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
        }
    });
}

void WindowIntegrationTests::WindowShowDialogDialogResultResetWhenCloseCanceled()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser owner;
    WindowAutoCloser dialog;

    RunOnUIThread([&]()
    {
        owner.Attach(ref new xaml::Window());
        owner->Activate();
        const HWND ownerHwnd = GetHwnd(owner.get());

        dialog.Attach(ref new xaml::Window());
        dialog->Owner = owner.get();

        int closedCount = 0;
        bool dialogResultWasNullAfterCancel = false;
        auto closedToken = dialog->Closed += ref new wf::TypedEventHandler<Platform::Object^, xaml::WindowEventArgs^>(
            [&](Platform::Object^, xaml::WindowEventArgs^ args)
            {
                ++closedCount;
                if (closedCount == 1)
                {
                    args->Handled = true;
                }
            });
        auto removeClosed = wil::scope_exit([&]()
        {
            dialog->Closed -= closedToken;
        });

        VERIFY_IS_TRUE(dialog->DispatcherQueue->TryEnqueue(
            ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
            {
                // First attempt: setting DialogResult = true triggers Close(), which is canceled by Closed handler.
                dialog->DialogResult = ref new Platform::Box<bool>(true);
                dialogResultWasNullAfterCancel = (dialog->DialogResult == nullptr);

                // Second attempt: setting DialogResult = false closes the dialog cleanly.
                dialog->DialogResult = ref new Platform::Box<bool>(false);
            })));

        Platform::IBox<bool>^ result = dialog->ShowDialog();
        VERIFY_ARE_EQUAL(2, closedCount);
        VERIFY_IS_TRUE(dialogResultWasNullAfterCancel);
        VERIFY_IS_NOT_NULL(result);
        VERIFY_IS_FALSE(result->Value);
        VERIFY_IS_NOT_NULL(dialog->DialogResult);
        VERIFY_IS_FALSE(dialog->DialogResult->Value);
        VERIFY_IS_TRUE(::IsWindowEnabled(ownerHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogNestedDialogsPreserveOuterOwnerDisabled()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser mainWindow;
    WindowAutoCloser dialogA;

    RunOnUIThread([&]()
    {
        mainWindow.Attach(ref new xaml::Window());
        mainWindow->Activate();
        const HWND mainHwnd = GetHwnd(mainWindow.get());

        dialogA.Attach(ref new xaml::Window());
        const HWND hwndA = GetHwnd(dialogA.get());
        dialogA->Owner = mainWindow.get();

        bool mainDisabledDuringB = false;
        bool dialogADisabledDuringB = false;
        bool dialogBEnabledDuringB = false;
        bool dialogAReEnabledAfterB = false;
        bool mainStillDisabledAfterB = false;
        Platform::IBox<bool>^ resultB = nullptr;

        VERIFY_IS_TRUE(dialogA->DispatcherQueue->TryEnqueue(
            ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
            {
                xaml::Window^ dialogB = ref new xaml::Window();
                const HWND hwndB = GetHwnd(dialogB);
                dialogB->Owner = dialogA.get();

                VERIFY_IS_TRUE(dialogB->DispatcherQueue->TryEnqueue(
                    ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
                    {
                        mainDisabledDuringB = (::IsWindowEnabled(mainHwnd) == FALSE);
                        dialogADisabledDuringB = (::IsWindowEnabled(hwndA) == FALSE);
                        dialogBEnabledDuringB = (::IsWindowEnabled(hwndB) != FALSE);
                        dialogB->DialogResult = ref new Platform::Box<bool>(true);
                    })));

                resultB = dialogB->ShowDialog();

                // After DialogB closes, DialogA must be re-enabled while MainWindow stays disabled.
                dialogAReEnabledAfterB = (::IsWindowEnabled(hwndA) != FALSE);
                mainStillDisabledAfterB = (::IsWindowEnabled(mainHwnd) == FALSE);

                dialogA->DialogResult = ref new Platform::Box<bool>(false);
            })));

        Platform::IBox<bool>^ resultA = dialogA->ShowDialog();

        VERIFY_IS_TRUE(mainDisabledDuringB);
        VERIFY_IS_TRUE(dialogADisabledDuringB);
        VERIFY_IS_TRUE(dialogBEnabledDuringB);
        VERIFY_IS_NOT_NULL(resultB);
        VERIFY_IS_TRUE(resultB->Value);
        VERIFY_IS_TRUE(dialogAReEnabledAfterB);
        VERIFY_IS_TRUE(mainStillDisabledAfterB);
        VERIFY_IS_NOT_NULL(resultA);
        VERIFY_IS_FALSE(resultA->Value);
        VERIFY_IS_TRUE(::IsWindowEnabled(mainHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowShowDialogUnownedModalWorksAndRestoresThreadWindow()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser mainWindow;
    WindowAutoCloser dialog;

    RunOnUIThread([&]()
    {
        mainWindow.Attach(ref new xaml::Window());
        mainWindow->Activate();
        const HWND mainHwnd = GetHwnd(mainWindow.get());

        dialog.Attach(ref new xaml::Window());

        bool mainDisabledWhileModal = false;
        VERIFY_IS_TRUE(dialog->DispatcherQueue->TryEnqueue(
            ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
            {
                mainDisabledWhileModal = (::IsWindowEnabled(mainHwnd) == FALSE);
                dialog->DialogResult = ref new Platform::Box<bool>(true);
            })));

        Platform::IBox<bool>^ result = dialog->ShowDialog();
        VERIFY_IS_TRUE(mainDisabledWhileModal);
        VERIFY_IS_NULL(dialog->Owner);
        VERIFY_IS_NOT_NULL(result);
        VERIFY_IS_TRUE(result->Value);
        VERIFY_IS_TRUE(::IsWindowEnabled(mainHwnd) != FALSE);
    });
}

void WindowIntegrationTests::WindowDialogResultAndShowDialogInvalidStates()
{
    TestCleanupWrapper cleanup;
    WindowAutoCloser window;
    WindowAutoCloser dialog;

    RunOnUIThread([&]()
    {
        // Default DialogResult is null; setting before ShowDialog -> E_INVALID_OPERATION.
        window.Attach(ref new xaml::Window());
        VERIFY_IS_NULL(window->DialogResult);
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            window->DialogResult = ref new Platform::Box<bool>(true);
        }));

        // Calling ShowDialog on an already visible window -> E_INVALID_OPERATION.
        window->Activate();
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            window->ShowDialog();
        }));

        // Calling ShowDialog on a closed window -> E_INVALID_OPERATION.
        window->Close();
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            window->ShowDialog();
        }));

        // Setting DialogResult after ShowDialog completes -> E_INVALID_OPERATION, reading still succeeds.
        dialog.Attach(ref new xaml::Window());
        VERIFY_IS_TRUE(dialog->DispatcherQueue->TryEnqueue(
            ref new Microsoft::UI::Dispatching::DispatcherQueueHandler([&]()
            {
                dialog->DialogResult = ref new Platform::Box<bool>(true);
            })));
        Platform::IBox<bool>^ result = dialog->ShowDialog();
        VERIFY_IS_NOT_NULL(result);
        VERIFY_IS_TRUE(result->Value);
        VERIFY_ARE_EQUAL(c_invalidOperationHr, CatchHResult([&]()
        {
            dialog->DialogResult = ref new Platform::Box<bool>(false);
        }));
        VERIFY_IS_NOT_NULL(dialog->DialogResult);
        VERIFY_IS_TRUE(dialog->DialogResult->Value);
    });
}

} } } } } }
#endif // MUX_PRERELEASE
