// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CommandBarWrappedCommandsIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace CommandBar {

    namespace
    {
        using ObjectVector = wfc::IObservableVector<Platform::Object^>;

        struct VectorChange
        {
            wfc::CollectionChange change;
            unsigned int index;
        };

        xaml_controls::AppBarButton^ MakeButton(Platform::String^ label)
        {
            auto button = ref new xaml_controls::AppBarButton();
            button->Label = label;
            return button;
        }

        // Loads a CommandBar with two primary commands and returns it.
        xaml_controls::CommandBar^ LoadCommandBar(xaml_controls::AppBarButton^ first, xaml_controls::AppBarButton^ second)
        {
            xaml_controls::CommandBar^ commandBar = nullptr;
            RunOnUIThread([&]()
            {
                commandBar = ref new xaml_controls::CommandBar();
                commandBar->IsDynamicOverflowEnabled = false;
                commandBar->Width = 800;
                commandBar->PrimaryCommands->Append(first);
                commandBar->PrimaryCommands->Append(second);
                TestServices::WindowHelper->WindowContent = commandBar;
            });
            TestServices::WindowHelper->WaitForIdle();
            return commandBar;
        }

        // Must be called on the UI thread. Returns the collection the template's PrimaryItemsControl displays.
        ObjectVector^ GetWrappedPrimaryCommands(xaml_controls::CommandBar^ commandBar)
        {
            auto itemsControl = dynamic_cast<xaml_controls::ItemsControl^>(TreeHelper::GetVisualChildByName(commandBar, L"PrimaryItemsControl"));
            VERIFY_IS_NOT_NULL(itemsControl);
            auto wrapped = dynamic_cast<ObjectVector^>(itemsControl->ItemsSource);
            VERIFY_IS_NOT_NULL(wrapped);
            return wrapped;
        }

        void VerifyItems(ObjectVector^ wrapped, std::initializer_list<Platform::Object^> expected)
        {
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(expected.size()), wrapped->Size);
            unsigned int index = 0;
            for (auto item : expected)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(item, wrapped->GetAt(index)));
                ++index;
            }
        }

        template <typename TOperation>
        HRESULT CaptureFailure(TOperation&& operation)
        {
            try
            {
                operation();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"  operation failed with HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                return e->HResult;
            }
            return S_OK;
        }

        std::vector<GUID> GetReportedIids(IInspectable* object)
        {
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(object->GetIids(&count, &iids));
            auto freeIids = wil::scope_exit([iids]() { CoTaskMemFree(iids); });
            return std::vector<GUID>(iids, iids + count);
        }

        bool ContainsIid(const std::vector<GUID>& iids, const GUID& iid)
        {
            return std::find(iids.begin(), iids.end(), iid) != iids.end();
        }
    }

    bool CommandBarWrappedCommandsIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CommandBarWrappedCommandsIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CommandBarWrappedCommandsIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CommandBarWrappedCommandsIntegrationTests::WrappedPrimaryCommandsForwardVectorOperations()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::AppBarButton^ first = nullptr;
        xaml_controls::AppBarButton^ second = nullptr;

        RunOnUIThread([&]()
        {
            first = MakeButton(L"first");
            second = MakeButton(L"second");
        });
        auto commandBar = LoadCommandBar(first, second);

        RunOnUIThread([&]()
        {
            auto wrapped = GetWrappedPrimaryCommands(commandBar);
            VerifyItems(wrapped, { first, second });

            auto log = std::make_shared<std::vector<VectorChange>>();
            auto token = wrapped->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [log](ObjectVector^, wfc::IVectorChangedEventArgs^ args)
                {
                    log->push_back({ args->CollectionChange, args->Index });
                });

            LOG_OUTPUT(L"IndexOf finds wrapped commands and reports absent ones as not found.");
            unsigned int index = 99;
            VERIFY_IS_TRUE(wrapped->IndexOf(second, &index));
            VERIFY_ARE_EQUAL(1u, index);
            VERIFY_IS_FALSE(wrapped->IndexOf(MakeButton(L"absent"), &index));

            LOG_OUTPUT(L"GetView reflects the wrapped commands.");
            auto view = wrapped->GetView();
            VERIFY_ARE_EQUAL(2u, view->Size);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(first, view->GetAt(0)));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(second, view->GetAt(1)));

            // Each mutation is forwarded to the wrapped command collection, whose notifications the wrapper re-raises.
            // Checks the notifications one mutation raised, starting at log index 'start'.
            auto verifySingleChange = [log](size_t start, wfc::CollectionChange change, unsigned int changeIndex)
            {
                VERIFY_ARE_EQUAL(static_cast<unsigned int>(start + 1), static_cast<unsigned int>(log->size()));
                if (log->size() == start + 1)
                {
                    VERIFY_ARE_EQUAL(change, (*log)[start].change);
                    VERIFY_ARE_EQUAL(changeIndex, (*log)[start].index);
                }
            };

            LOG_OUTPUT(L"InsertAt(0) inserts before the existing commands and raises ItemInserted at 0.");
            auto inserted = MakeButton(L"inserted");
            size_t start = log->size();
            wrapped->InsertAt(0, inserted);
            VerifyItems(wrapped, { inserted, first, second });
            verifySingleChange(start, wfc::CollectionChange::ItemInserted, 0u);

            // The command collection's SetAt raises ItemChanged after the replacement; its generated base implements the
            // replacement through its own InsertAt and RemoveAt, whose notifications are also forwarded. Only the final
            // ItemChanged is part of the contract checked here; the intermediate notifications are logged.
            LOG_OUTPUT(L"SetAt replaces a command and ends with ItemChanged at 0.");
            auto replacement = MakeButton(L"replacement");
            start = log->size();
            wrapped->SetAt(0, replacement);
            VerifyItems(wrapped, { replacement, first, second });
            for (size_t i = start; i < log->size(); ++i)
            {
                LOG_OUTPUT(L"  SetAt notification: change %d at index %u", static_cast<int>((*log)[i].change), (*log)[i].index);
            }
            VERIFY_IS_TRUE(log->size() > start);
            if (log->size() > start)
            {
                VERIFY_ARE_EQUAL(wfc::CollectionChange::ItemChanged, log->back().change);
                VERIFY_ARE_EQUAL(0u, log->back().index);
            }

            LOG_OUTPUT(L"RemoveAt removes a command and raises ItemRemoved at 0.");
            start = log->size();
            wrapped->RemoveAt(0);
            VerifyItems(wrapped, { first, second });
            verifySingleChange(start, wfc::CollectionChange::ItemRemoved, 0u);

            LOG_OUTPUT(L"Append adds at the end (ItemInserted at 2); RemoveAtEnd removes it again (ItemRemoved at 2).");
            auto appended = MakeButton(L"appended");
            start = log->size();
            wrapped->Append(appended);
            VerifyItems(wrapped, { first, second, appended });
            verifySingleChange(start, wfc::CollectionChange::ItemInserted, 2u);
            start = log->size();
            wrapped->RemoveAtEnd();
            VerifyItems(wrapped, { first, second });
            verifySingleChange(start, wfc::CollectionChange::ItemRemoved, 2u);

            LOG_OUTPUT(L"RemoveAt in the middle removes exactly the addressed command (ItemRemoved at 1).");
            auto last = MakeButton(L"last");
            wrapped->Append(last);
            VerifyItems(wrapped, { first, second, last });
            start = log->size();
            wrapped->RemoveAt(1);
            VerifyItems(wrapped, { first, last });
            verifySingleChange(start, wfc::CollectionChange::ItemRemoved, 1u);
            start = log->size();
            wrapped->RemoveAt(1);
            VerifyItems(wrapped, { first });
            verifySingleChange(start, wfc::CollectionChange::ItemRemoved, 1u);

            LOG_OUTPUT(L"Clear empties the wrapped commands and raises one Reset notification.");
            start = log->size();
            wrapped->Clear();
            VERIFY_ARE_EQUAL(0u, wrapped->Size);
            VERIFY_ARE_EQUAL(0u, view->Size);
            verifySingleChange(start, wfc::CollectionChange::Reset, 0u);

            wrapped->VectorChanged -= token;
        });
    }

    void CommandBarWrappedCommandsIntegrationTests::WrappedCommandsRejectNonCommandBarElements()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        xaml_controls::AppBarButton^ first = nullptr;
        xaml_controls::AppBarButton^ second = nullptr;

        RunOnUIThread([&]()
        {
            first = MakeButton(L"first");
            second = MakeButton(L"second");
        });
        auto commandBar = LoadCommandBar(first, second);

        RunOnUIThread([&]()
        {
            auto wrapped = GetWrappedPrimaryCommands(commandBar);
            auto notACommand = ref new xaml_controls::Border();

            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([wrapped, notACommand]() { wrapped->Append(notACommand); }));
            VerifyItems(wrapped, { first, second });

            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([wrapped, notACommand]() { wrapped->InsertAt(0, notACommand); }));
            VerifyItems(wrapped, { first, second });

            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([wrapped, notACommand]() { wrapped->SetAt(1, notACommand); }));
            VerifyItems(wrapped, { first, second });

            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([wrapped, notACommand]()
            {
                unsigned int index = 0;
                wrapped->IndexOf(notACommand, &index);
            }));
            VerifyItems(wrapped, { first, second });

            LOG_OUTPUT(L"An AppBarButton is still accepted afterwards.");
            auto appended = MakeButton(L"appended");
            wrapped->Append(appended);
            VerifyItems(wrapped, { first, second, appended });
        });
    }

    void CommandBarWrappedCommandsIntegrationTests::WrappedCommandsListPublicInterfacesFromGetIids()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::AppBarButton^ first = nullptr;
        xaml_controls::AppBarButton^ second = nullptr;

        RunOnUIThread([&]()
        {
            first = MakeButton(L"first");
            second = MakeButton(L"second");
        });
        auto commandBar = LoadCommandBar(first, second);

        RunOnUIThread([&]()
        {
            auto wrapped = GetWrappedPrimaryCommands(commandBar);
            auto wrappedInspectable = reinterpret_cast<IInspectable*>(wrapped);
            auto iids = GetReportedIids(wrappedInspectable);
            LOG_OUTPUT(L"GetIids reported %u interfaces.", static_cast<unsigned int>(iids.size()));

            VERIFY_IS_TRUE(ContainsIid(iids, __uuidof(wfc::IIterable<Platform::Object^>^)));
            VERIFY_IS_TRUE(ContainsIid(iids, __uuidof(wfc::IVector<Platform::Object^>^)));
            VERIFY_IS_TRUE(ContainsIid(iids, __uuidof(wfc::IObservableVector<Platform::Object^>^)));

            LOG_OUTPUT(L"Every reported interface can be queried.");
            for (const auto& iid : iids)
            {
                Microsoft::WRL::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(wrappedInspectable->QueryInterface(iid, reinterpret_cast<void**>(queried.GetAddressOf())));
                VERIFY_IS_NOT_NULL(queried.Get());
            }
        });
    }

} } } } } }
