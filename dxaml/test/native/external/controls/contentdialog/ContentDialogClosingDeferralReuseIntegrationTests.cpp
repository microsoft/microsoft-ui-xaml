// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ContentDialogClosingDeferralReuseIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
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

} } } } } }