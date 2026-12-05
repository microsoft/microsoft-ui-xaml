// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ContentDialogClosingDeferralIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <PopupsAndMenusTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ContentDialog {

    namespace
    {
        // Read and written on the UI thread only.
        struct ClosingLog
        {
            int count = 0;
            int deferralsToTake = 1;
            xaml_controls::ContentDialogResult lastResult = xaml_controls::ContentDialogResult::Secondary;
            xaml_controls::ContentDialogClosingEventArgs^ lastArgs = nullptr;
            std::vector<xaml_controls::ContentDialogClosingDeferral^> deferrals;
        };

        struct DialogScene
        {
            xaml_controls::ContentDialog^ dialog = nullptr;
            std::shared_ptr<ClosingLog> closing = std::make_shared<ClosingLog>();
            std::shared_ptr<int> closedCount = std::make_shared<int>(0);
            std::shared_ptr<Event> closedEvent = std::make_shared<Event>();
            wf::IAsyncOperation<xaml_controls::ContentDialogResult>^ showOperation = nullptr;
        };

        // The open popup that hosts the dialog (an open dialog also opens a smoke-layer popup). UI thread only.
        xaml_primitives::Popup^ FindOpenDialogPopup(xaml_controls::ContentDialog^ dialog)
        {
            xaml_primitives::Popup^ dialogPopup = nullptr;
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(dialog->XamlRoot);
            for (unsigned int i = 0; i < popups->Size; ++i)
            {
                if (ControlHelper::AreSameObject(popups->GetAt(i)->Child, dialog))
                {
                    dialogPopup = popups->GetAt(i);
                }
            }
            return dialogPopup;
        }

        // Calls GetDeferral and returns its HRESULT instead of throwing; *deferral receives the result (null on failure). UI thread only.
        HRESULT TryGetDeferral(xaml_controls::ContentDialogClosingEventArgs^ args, xaml_controls::ContentDialogClosingDeferral^* deferral)
        {
            *deferral = nullptr;
            try
            {
                DisableErrorReportingScopeGuard errorGuard;
                *deferral = args->GetDeferral();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
        }

        // Completes outstanding deferrals and hides the dialog if it is still showing. Never throws (used from scope_exit).
        void ReleaseDialogNoThrow(xaml_controls::ContentDialog^ dialog, std::shared_ptr<ClosingLog> closing)
        {
            try
            {
                RunOnUIThread([dialog, closing]()
                {
                    closing->deferralsToTake = 0;
                    if (closing->lastArgs)
                    {
                        closing->lastArgs->Cancel = false;
                    }
                    for (auto deferral : closing->deferrals)
                    {
                        deferral->Complete();
                    }
                    closing->deferrals.clear();
                    if (FindOpenDialogPopup(dialog))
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
        }

        // Shows a dialog whose Closing handler takes closing->deferralsToTake deferrals and keeps the event args.
        template <typename TClosingRegistration, typename TClosedRegistration, typename TOpenedRegistration>
        void ShowDialog(DialogScene& scene, TClosingRegistration& closingRegistration, TClosedRegistration& closedRegistration, TOpenedRegistration& openedRegistration)
        {
            auto loaded = std::make_shared<Event>();
            auto opened = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, Loaded);

            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
                loadedRegistration.Attach(root, ref new xaml::RoutedEventHandler([loaded](Platform::Object^, xaml::RoutedEventArgs^) { loaded->Set(); }));
                TestServices::WindowHelper->WindowContent = root;
            });
            loaded->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            auto closing = scene.closing;
            auto closedCount = scene.closedCount;
            auto closedEvent = scene.closedEvent;
            RunOnUIThread([&]()
            {
                scene.dialog = ref new xaml_controls::ContentDialog();
                scene.dialog->Title = L"Closing deferral";
                scene.dialog->Content = L"Content";
                scene.dialog->CloseButtonText = L"Close";
                scene.dialog->XamlRoot = TestServices::WindowHelper->WindowContent->XamlRoot;

                closingRegistration.Attach(scene.dialog, ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^>(
                    [closing](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosingEventArgs^ args)
                {
                    ++closing->count;
                    closing->lastResult = args->Result;
                    closing->lastArgs = args;
                    for (int i = 0; i < closing->deferralsToTake; ++i)
                    {
                        closing->deferrals.push_back(args->GetDeferral());
                    }
                }));
                closedRegistration.Attach(scene.dialog, ref new wf::TypedEventHandler<xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosedEventArgs^>(
                    [closedCount, closedEvent](xaml_controls::ContentDialog^, xaml_controls::ContentDialogClosedEventArgs^)
                {
                    ++(*closedCount);
                    closedEvent->Set();
                }));
                openedRegistration.Attach(scene.dialog, [opened]() { opened->Set(); });

                scene.showOperation = scene.dialog->ShowAsync();
            });
            opened->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool ContentDialogClosingDeferralIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ContentDialogClosingDeferralIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ContentDialogClosingDeferralIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ContentDialogClosingDeferralIntegrationTests::VerifyClosingDeferralsHoldCloseUntilAllComplete()
    {
        TestCleanupWrapper cleanup;

        DialogScene scene;
        scene.closing->deferralsToTake = 2;
        auto closingRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closing);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        ShowDialog(scene, closingRegistration, closedRegistration, openedRegistration);
        auto releaseOnExit = wil::scope_exit([scene]() { ReleaseDialogNoThrow(scene.dialog, scene.closing); });

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(FindOpenDialogPopup(scene.dialog));
            scene.dialog->Hide();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Hide raised Closing with result None; the handler took two deferrals, so the dialog stays open.");
            VERIFY_ARE_EQUAL(1, scene.closing->count);
            VERIFY_ARE_EQUAL(xaml_controls::ContentDialogResult::None, scene.closing->lastResult);
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(scene.closing->deferrals.size()));
            if (scene.closing->deferrals.size() != 2)
            {
                return;
            }
            VERIFY_IS_NOT_NULL(scene.closing->deferrals[0]);
            VERIFY_IS_NOT_NULL(scene.closing->deferrals[1]);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(scene.closing->deferrals[0], scene.closing->deferrals[1]));
            VERIFY_IS_NOT_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Started, scene.showOperation->Status);

            LOG_OUTPUT(L"The Closing event args report their runtime class and their public interface.");
            auto args = scene.closing->lastArgs;
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Microsoft.UI.Xaml.Controls.ContentDialogClosingEventArgs", PopupsAndMenusTestHelpers::GetRuntimeClassName(args)));
            PopupsAndMenusTestHelpers::VerifyReportedIidsAreQueryable(args, __uuidof(xaml_controls::IContentDialogClosingEventArgs^));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, *scene.closedCount);

        LOG_OUTPUT(L"Completing one of the two deferrals does not close the dialog.");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(scene.closing->deferrals.size()));
            if (scene.closing->deferrals.size() != 2)
            {
                return;
            }
            scene.closing->deferrals[0]->Complete();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, *scene.closedCount);
            VERIFY_IS_NOT_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Started, scene.showOperation->Status);
        });

        LOG_OUTPUT(L"Completing the second deferral closes the dialog with the Closing result.");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(scene.closing->deferrals.size()));
            if (scene.closing->deferrals.size() != 2)
            {
                return;
            }
            scene.closing->deferrals[1]->Complete();
            scene.closing->deferrals.clear();
        });
        scene.closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *scene.closedCount);
            VERIFY_ARE_EQUAL(1, scene.closing->count);
            VERIFY_IS_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, scene.showOperation->Status);
            VERIFY_ARE_EQUAL(xaml_controls::ContentDialogResult::None, scene.showOperation->GetResults());

            LOG_OUTPUT(L"Once its close completed, the Closing args of that close no longer hand out deferrals.");
            auto completedArgs = scene.closing->lastArgs;
            VERIFY_IS_NOT_NULL(completedArgs);
            if (!completedArgs)
            {
                return;
            }
            xaml_controls::ContentDialogClosingDeferral^ lateDeferral = nullptr;
            VERIFY_ARE_EQUAL(E_FAIL, TryGetDeferral(completedArgs, &lateDeferral));
            VERIFY_IS_NULL(lateDeferral);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The rejected request changes nothing: no new Closing or Closed, the dialog stays closed with its result.");
            VERIFY_ARE_EQUAL(1, scene.closing->count);
            VERIFY_ARE_EQUAL(1, *scene.closedCount);
            VERIFY_IS_TRUE(scene.closing->deferrals.empty());
            VERIFY_IS_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, scene.showOperation->Status);
            VERIFY_ARE_EQUAL(xaml_controls::ContentDialogResult::None, scene.showOperation->GetResults());
        });
    }

    void ContentDialogClosingDeferralIntegrationTests::VerifyCancelSetBeforeDeferralCompletesKeepsDialogOpen()
    {
        TestCleanupWrapper cleanup;

        DialogScene scene;
        scene.closing->deferralsToTake = 1;
        auto closingRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closing);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Closed);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ContentDialog, Opened);
        ShowDialog(scene, closingRegistration, closedRegistration, openedRegistration);
        auto releaseOnExit = wil::scope_exit([scene]() { ReleaseDialogNoThrow(scene.dialog, scene.closing); });

        RunOnUIThread([&]() { scene.dialog->Hide(); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, scene.closing->count);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(scene.closing->deferrals.size()));
            if (scene.closing->deferrals.size() != 1 || !scene.closing->lastArgs)
            {
                return;
            }
            VERIFY_IS_FALSE(scene.closing->lastArgs->Cancel);

            LOG_OUTPUT(L"Cancel is set after the handler returned, then the deferral completes.");
            scene.closing->lastArgs->Cancel = true;
            scene.closing->deferrals[0]->Complete();
            scene.closing->deferrals.clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        xaml_controls::ContentDialogClosingEventArgs^ firstArgs = nullptr;
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The canceled close leaves the dialog open and ShowAsync pending.");
            VERIFY_ARE_EQUAL(0, *scene.closedCount);
            VERIFY_IS_NOT_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Started, scene.showOperation->Status);
            firstArgs = scene.closing->lastArgs;

            LOG_OUTPUT(L"Hide again; this close takes one deferral and is not canceled.");
            scene.closing->deferralsToTake = 1;
            scene.dialog->Hide();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, scene.closing->count);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(scene.closing->deferrals.size()));
            VERIFY_IS_NOT_NULL(firstArgs);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(firstArgs, scene.closing->lastArgs));
            VERIFY_IS_NOT_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(0, *scene.closedCount);
            if (!firstArgs)
            {
                return;
            }

            LOG_OUTPUT(L"While the second close is deferred, the args of the first (completed) close cannot add a deferral to it.");
            xaml_controls::ContentDialogClosingDeferral^ staleDeferral = nullptr;
            VERIFY_ARE_EQUAL(E_FAIL, TryGetDeferral(firstArgs, &staleDeferral));
            VERIFY_IS_NULL(staleDeferral);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(scene.closing->deferrals.size()));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The rejected request changes nothing: the dialog still waits for the second close's deferral.");
            VERIFY_ARE_EQUAL(2, scene.closing->count);
            VERIFY_ARE_EQUAL(0, *scene.closedCount);
            VERIFY_IS_NOT_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Started, scene.showOperation->Status);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(scene.closing->deferrals.size()));
            if (scene.closing->deferrals.size() != 1)
            {
                return;
            }

            LOG_OUTPUT(L"Completing the second close's deferral closes the dialog.");
            scene.closing->deferrals[0]->Complete();
            scene.closing->deferrals.clear();
        });
        scene.closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, scene.closing->count);
            VERIFY_IS_FALSE(scene.closing->lastArgs->Cancel);
            VERIFY_ARE_EQUAL(1, *scene.closedCount);
            VERIFY_IS_NULL(FindOpenDialogPopup(scene.dialog));
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, scene.showOperation->Status);
            VERIFY_ARE_EQUAL(xaml_controls::ContentDialogResult::None, scene.showOperation->GetResults());
            firstArgs = nullptr;
        });
    }

} } } } } }
