// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ContentDialogClosingDeferralReuseIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <TreeHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ContentDialog {

    namespace
    {
        // Read and written on the UI thread only.
        struct DeferralLog
        {
            int closing = 0;
            int closed = 0;
            bool completed = false;
            xaml_controls::ContentDialogClosingDeferral^ deferral = nullptr;
        };

        // An open dialog also has a smoke-layer popup, so look for the popup hosting the dialog. UI thread only.
        bool IsDialogPopupOpen(xaml_controls::ContentDialog^ dialog)
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(dialog->XamlRoot);
            for (unsigned int i = 0; i < popups->Size; ++i)
            {
                if (ControlHelper::AreSameObject(popups->GetAt(i)->Child, dialog))
                {
                    return true;
                }
            }
            return false;
        }

        HRESULT TryComplete(xaml_controls::ContentDialogClosingDeferral^ deferral)
        {
            try
            {
                DisableErrorReportingScopeGuard errorGuard;
                deferral->Complete();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
        }
    }

    bool ContentDialogClosingDeferralReuseIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ContentDialogClosingDeferralReuseIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ContentDialogClosingDeferralReuseIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ContentDialogClosingDeferralReuseIntegrationTests::VerifyCompletedClosingDeferralRejectsSecondComplete()
    {
        TestCleanupWrapper cleanup;

        auto log = std::make_shared<DeferralLog>();
        auto opened = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();
        auto closingRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closing);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        xaml_controls::ContentDialog^ dialog = nullptr;
        wf::IAsyncOperation<xaml_controls::ContentDialogResult>^ showOperation = nullptr;

        RunOnUIThread([&]() { TestServices::WindowHelper->WindowContent = ref new xaml_controls::Grid(); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            dialog = ref new xaml_controls::ContentDialog();
            dialog->Content = L"Content";
            dialog->CloseButtonText = L"Close";
            dialog->XamlRoot = TestServices::WindowHelper->WindowContent->XamlRoot;
            closingRegistration.Attach(dialog, ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^>(
                [log](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^ args)
            {
                ++log->closing;
                if (!log->deferral)
                {
                    log->deferral = args->GetDeferral();
                }
            }));
            closedRegistration.Attach(dialog, [log, closedEvent]() { ++log->closed; closedEvent->Set(); });
            openedRegistration.Attach(dialog, [opened]() { opened->Set(); });
            showOperation = dialog->ShowAsync();
        });
        auto releaseOnExit = wil::scope_exit([dialog, log]()
        {
            try
            {
                RunOnUIThread([dialog, log]()
                {
                    if (log->deferral && !log->completed)
                    {
                        log->completed = true;
                        TryComplete(log->deferral);
                    }
                    log->deferral = nullptr;
                    if (IsDialogPopupOpen(dialog))
                    {
                        dialog->Hide();
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the ContentDialog failed.");
            }
        });
        opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { dialog->Hide(); });
        TestServices::WindowHelper->WaitForIdle();

        int closingCount = 0;
        bool openWhileDeferred = false;
        Platform::String^ className = nullptr;
        ULONG iidCount = 0;
        ULONG queryableIids = 0;
        bool reportsDeferralInterface = false;
        HRESULT deferralInterfaceQuery = E_UNEXPECTED;
        HRESULT unrelatedQuery = S_OK;
        RunOnUIThread([&]()
        {
            closingCount = log->closing;
            openWhileDeferred = IsDialogPopupOpen(dialog) && log->closed == 0;
            if (!log->deferral)
            {
                return;
            }
            auto inspectable = reinterpret_cast<IInspectable*>(log->deferral);
            HSTRING name = nullptr;
            if (SUCCEEDED(inspectable->GetRuntimeClassName(&name)))
            {
                className = ref new Platform::String(WindowsGetStringRawBuffer(name, nullptr));
                WindowsDeleteString(name);
            }
            const GUID deferralIid = __uuidof(xaml_controls::IContentDialogClosingDeferral^);
            IID* iids = nullptr;
            if (SUCCEEDED(inspectable->GetIids(&iidCount, &iids)))
            {
                auto freeIids = wil::scope_exit([iids]() { CoTaskMemFree(iids); });
                for (ULONG i = 0; i < iidCount; ++i)
                {
                    reportsDeferralInterface |= (iids[i] == deferralIid);
                    wrl::ComPtr<IUnknown> queried;
                    queryableIids += SUCCEEDED(inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(queried.GetAddressOf()))) ? 1 : 0;
                }
            }
            wrl::ComPtr<IUnknown> queried;
            deferralInterfaceQuery = inspectable->QueryInterface(deferralIid, reinterpret_cast<void**>(queried.GetAddressOf()));
            unrelatedQuery = inspectable->QueryInterface(IID_IPersist, reinterpret_cast<void**>(queried.ReleaseAndGetAddressOf()));
        });

        LOG_OUTPUT(L"Hide raised Closing; the handler took a deferral, so the dialog stays open.");
        VERIFY_ARE_EQUAL(1, closingCount);
        VERIFY_IS_TRUE(openWhileDeferred);
        VERIFY_IS_NOT_NULL(className);
        if (!className)
        {
            return;
        }
        LOG_OUTPUT(L"The deferral reports its runtime class and public interface; every reported interface is queryable.");
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Microsoft.UI.Xaml.Controls.ContentDialogClosingDeferral", className));
        VERIFY_IS_GREATER_THAN(iidCount, 0u);
        VERIFY_ARE_EQUAL(iidCount, queryableIids);
        VERIFY_IS_TRUE(reportsDeferralInterface);
        VERIFY_ARE_EQUAL(S_OK, deferralInterfaceQuery);
        VERIFY_ARE_EQUAL(E_NOINTERFACE, unrelatedQuery);

        HRESULT firstComplete = E_UNEXPECTED;
        int closedBeforeComplete = -1;
        bool openBeforeComplete = false;
        RunOnUIThread([&]()
        {
            closedBeforeComplete = log->closed;
            openBeforeComplete = IsDialogPopupOpen(dialog);
            log->completed = true;
            firstComplete = TryComplete(log->deferral);
        });
        LOG_OUTPUT(L"The dialog was still open with no Closed event until the deferral was completed.");
        VERIFY_ARE_EQUAL(0, closedBeforeComplete);
        VERIFY_IS_TRUE(openBeforeComplete);
        VERIFY_ARE_EQUAL(S_OK, firstComplete);
        closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        HRESULT secondComplete = S_OK;
        RunOnUIThread([&]() { secondComplete = TryComplete(log->deferral); });
        TestServices::WindowHelper->WaitForIdle();
        DeferralLog after;
        bool stillOpen = true;
        auto status = wf::AsyncStatus::Started;
        auto result = xaml_controls::ContentDialogResult::Primary;
        RunOnUIThread([&]()
        {
            after = *log;
            stillOpen = IsDialogPopupOpen(dialog);
            status = showOperation->Status;
            if (status == wf::AsyncStatus::Completed)
            {
                result = showOperation->GetResults();
            }
            after.deferral = log->deferral = nullptr;
            showOperation = nullptr;
        });

        LOG_OUTPUT(L"Completing the deferral again fails and changes nothing: one Closing, one Closed, closed with result None.");
        VERIFY_IS_TRUE(FAILED(secondComplete));
        VERIFY_ARE_EQUAL(1, after.closing);
        VERIFY_ARE_EQUAL(1, after.closed);
        VERIFY_IS_FALSE(stillOpen);
        VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, status);
        VERIFY_ARE_EQUAL(xaml_controls::ContentDialogResult::None, result);
    }

    void ContentDialogClosingDeferralReuseIntegrationTests::VerifyButtonClickDeferralSurvivesAnotherDialogClosing()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ContentDialogButtonClickDeferral^ deferral = nullptr;
        int closedCountA = 0;
        auto clickedA = std::make_shared<Event>();
        auto openedA = std::make_shared<Event>();
        auto openedB = std::make_shared<Event>();
        auto closedA = std::make_shared<Event>();
        auto closedB = std::make_shared<Event>();
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, PrimaryButtonClick);
        auto closedRegistrationA = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto closedRegistrationB = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto openedRegistrationA = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        auto openedRegistrationB = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        xaml_controls::ContentDialog^ dialogA = nullptr;
        xaml_controls::ContentDialog^ dialogB = nullptr;

        // In-place dialogs under different parents can be open at the same time.
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"    <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>"
                L"    <Border><ContentDialog x:Name='A' Content='A' PrimaryButtonText='OK'/></Border>"
                L"    <Border Grid.Column='1'><ContentDialog x:Name='B' Content='B' PrimaryButtonText='OK'/></Border>"
                L"</Grid>"));
            dialogA = safe_cast<xaml_controls::ContentDialog^>(root->FindName(L"A"));
            dialogB = safe_cast<xaml_controls::ContentDialog^>(root->FindName(L"B"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            clickRegistration.Attach(dialogA, ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogButtonClickEventArgs^>(
                [&deferral, clickedA](xaml_controls::ContentDialog^, xaml_controls::ContentDialogButtonClickEventArgs^ args)
            {
                deferral = args->GetDeferral();
                clickedA->Set();
            }));
            closedRegistrationA.Attach(dialogA, [&closedCountA, closedA]() { ++closedCountA; closedA->Set(); });
            closedRegistrationB.Attach(dialogB, [closedB]() { closedB->Set(); });
            openedRegistrationA.Attach(dialogA, [openedA]() { openedA->Set(); });
            openedRegistrationB.Attach(dialogB, [openedB]() { openedB->Set(); });
            dialogA->ShowAsync(xaml_controls::ContentDialogPlacement::InPlace);
            dialogB->ShowAsync(xaml_controls::ContentDialogPlacement::InPlace);
        });

        auto releaseOnExit = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    deferral = nullptr;
                    dialogA->Hide();
                    dialogB->Hide();
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: hiding the ContentDialogs failed.");
            }
        });

        openedA->WaitForDefault();
        openedB->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto invokePrimary = [](xaml_controls::ContentDialog^ dialog)
        {
            RunOnUIThread([dialog]()
            {
                auto button = safe_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(dialog, L"PrimaryButton"));
                auto peer = ref new xaml_automation_peers::ButtonAutomationPeer(button);
                peer->Invoke();
            });
        };

        LOG_OUTPUT(L"Dialog A takes a PrimaryButtonClick deferral and stays open.");
        invokePrimary(dialogA);
        clickedA->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Dialog B closes without a deferral while A's deferral is outstanding.");
        invokePrimary(dialogB);
        closedB->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        HRESULT complete = E_UNEXPECTED;
        int closedBeforeComplete = -1;
        RunOnUIThread([&]()
        {
            closedBeforeComplete = closedCountA;
            VERIFY_IS_NOT_NULL(deferral);
            try
            {
                DisableErrorReportingScopeGuard errorGuard;
                deferral->Complete();
                complete = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                complete = e->HResult;
            }
        });

        LOG_OUTPUT(L"Completing A's deferral succeeds and closes A.");
        VERIFY_ARE_EQUAL(0, closedBeforeComplete);
        VERIFY_ARE_EQUAL(S_OK, complete);
        if (SUCCEEDED(complete))
        {
            closedA->WaitForDefault();
        }
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, closedCountA);
            deferral = nullptr;
        });
    }

    void ContentDialogClosingDeferralReuseIntegrationTests::VerifyLateClosingDeferralAfterDialogClosedAnotherWayIsNoOp()
    {
        TestCleanupWrapper cleanup;

        auto log = std::make_shared<DeferralLog>();
        int closedCountB = 0;
        auto openedA = std::make_shared<Event>();
        auto openedB = std::make_shared<Event>();
        auto closedA = std::make_shared<Event>();
        auto closedB = std::make_shared<Event>();
        auto closingRegistrationA = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closing);
        auto closedRegistrationA = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto closedRegistrationB = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto openedRegistrationA = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        auto openedRegistrationB = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        xaml_controls::ContentDialog^ dialogA = nullptr;
        xaml_controls::ContentDialog^ dialogB = nullptr;
        wf::IAsyncOperation<xaml_controls::ContentDialogResult>^ showOperationA = nullptr;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"    <Grid.ColumnDefinitions><ColumnDefinition/><ColumnDefinition/></Grid.ColumnDefinitions>"
                L"    <Border><ContentDialog x:Name='A' Content='A' CloseButtonText='Close'/></Border>"
                L"    <Border Grid.Column='1'><ContentDialog x:Name='B' Content='B' CloseButtonText='Close'/></Border>"
                L"</Grid>"));
            dialogA = safe_cast<xaml_controls::ContentDialog^>(root->FindName(L"A"));
            dialogB = safe_cast<xaml_controls::ContentDialog^>(root->FindName(L"B"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            closingRegistrationA.Attach(dialogA, ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^>(
                [log](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^ args)
            {
                ++log->closing;
                if (!log->deferral)
                {
                    log->deferral = args->GetDeferral();
                }
            }));
            closedRegistrationA.Attach(dialogA, [log, closedA]() { ++log->closed; closedA->Set(); });
            closedRegistrationB.Attach(dialogB, [&closedCountB, closedB]() { ++closedCountB; closedB->Set(); });
            openedRegistrationA.Attach(dialogA, [openedA]() { openedA->Set(); });
            openedRegistrationB.Attach(dialogB, [openedB]() { openedB->Set(); });
            showOperationA = dialogA->ShowAsync(xaml_controls::ContentDialogPlacement::InPlace);
            dialogB->ShowAsync(xaml_controls::ContentDialogPlacement::InPlace);
        });

        auto releaseOnExit = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (log->deferral && !log->completed)
                    {
                        log->completed = true;
                        TryComplete(log->deferral);
                    }
                    log->deferral = nullptr;
                    showOperationA = nullptr;
                    dialogA->Hide();
                    dialogB->Hide();
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: hiding the ContentDialogs failed.");
            }
        });

        openedA->WaitForDefault();
        openedB->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::Button^ closeButtonA = nullptr;
        RunOnUIThread([&]()
        {
            closeButtonA = safe_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(dialogA, L"CloseButton"));
            auto closeButtonB = safe_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(dialogB, L"CloseButton"));
            VERIFY_IS_NOT_NULL(closeButtonA);
            VERIFY_IS_TRUE(closeButtonB->Focus(xaml::FocusState::Programmatic));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Dialog A takes a Closing deferral and stays open.");
        RunOnUIThread([&]() { dialogA->Hide(); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->closing);
            VERIFY_ARE_EQUAL(0, log->closed);
            VERIFY_IS_NOT_NULL(log->deferral);
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Started, showOperationA->Status);
        });

        // Focus entering A's layout root updates A's visual state, which moves an in-place dialog with a
        // hide in progress to DialogHidden and finishes closing it without waiting for the deferral.
        // That early close is an existing bug, tracked in
        // https://github.com/microsoft/microsoft-ui-xaml/issues/13360. This test relies on it to reach a late
        // Complete. If it's fixed, A stays open until the deferral completes and closedA never fires.
        //
        // A's continuation is already armed when the deferral is taken, so the late Complete is made
        // inert by OnFinishedClosing disconnecting and retiring the closing deferral manager. The guard
        // at the top of HideAfterDeferralWorker would also stop it; this test doesn't tell the two apart.
        LOG_OUTPUT(L"Moving focus into A finishes closing A by another path while A's deferral is still pending.");
        RunOnUIThread([&]() { VERIFY_IS_TRUE(closeButtonA->Focus(xaml::FocusState::Programmatic)); });
        closedA->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        HRESULT lateComplete = E_UNEXPECTED;
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->closed);
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, showOperationA->Status);
            log->completed = true;
            lateComplete = TryComplete(log->deferral);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Completing A's old deferral succeeds and changes nothing: one Closing, one Closed, B still open.");
        VERIFY_ARE_EQUAL(S_OK, lateComplete);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, log->closing);
            VERIFY_ARE_EQUAL(1, log->closed);
            VERIFY_ARE_EQUAL(0, closedCountB);
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, showOperationA->Status);
        });

        LOG_OUTPUT(L"Dialog B still closes normally.");
        RunOnUIThread([&]() { dialogB->Hide(); });
        closedB->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, closedCountB);
            VERIFY_ARE_EQUAL(1, log->closed);
            log->deferral = nullptr;
        });
    }

} } } } } }