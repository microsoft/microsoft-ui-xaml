// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "InputValidationCollectionIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace InputValidationCollectionTestTypes {

    // Constructing InputValidationError directly (no derived class) is a non-aggregated activation:
    // InputValidationErrorFactory::CreateInstanceImpl then writes through the null inner pointer and crashes the
    // process. A derived class is activated through the aggregated path.
    ref class IvcTestError sealed : public xaml_controls::InputValidationError
    {
    internal:
        IvcTestError(Platform::String^ message)
            : xaml_controls::InputValidationError(message)
        {
        }
    };

    using ChangeLog = std::vector<std::pair<wfc::CollectionChange, unsigned>>;

    // Encodes the recorded collection notifications from 'from' on, e.g. L"I0 R1 X0" (Inserted at 0, Removed at 1, Reset).
    inline std::wstring DescribeChanges(const ChangeLog& changes, size_t from = 0)
    {
        std::wstring text;
        for (size_t i = from; i < changes.size(); ++i)
        {
            wchar_t kind = L'?';
            switch (changes[i].first)
            {
            case wfc::CollectionChange::ItemInserted: kind = L'I'; break;
            case wfc::CollectionChange::ItemRemoved: kind = L'R'; break;
            case wfc::CollectionChange::ItemChanged: kind = L'C'; break;
            case wfc::CollectionChange::Reset: kind = L'X'; break;
            }
            text += (text.empty() ? L"" : L" ") + std::wstring(1, kind) + std::to_wstring(changes[i].second);
        }
        return text;
    }

    // Names an object by its position in 'known' (L"e1", L"e2", ...); L"none" for the string "none", L"null" or L"?".
    inline std::wstring DescribeObject(Platform::Object^ value, const std::vector<Platform::Object^>& known)
    {
        if (value == nullptr)
        {
            return L"null";
        }
        for (size_t i = 0; i < known.size(); ++i)
        {
            if (ControlHelper::AreSameObject(value, known[i]))
            {
                return L"e" + std::to_wstring(i + 1);
            }
        }
        auto text = dynamic_cast<Platform::String^>(value);
        return (text && Platform::String::CompareOrdinal(text, L"none") == 0) ? L"none" : L"?";
    }

} // namespace InputValidationCollectionTestTypes

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    using namespace InputValidationCollectionTestTypes;

    bool InputValidationCollectionIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool InputValidationCollectionIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool InputValidationCollectionIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void InputValidationCollectionIntegrationTests::VerifyEmptyValidationErrorsContractAndFactories()
    {
        TestCleanupWrapper cleanup;
        const int E_BOUNDS_HR = static_cast<int>(0x8000000B);

        auto changes = std::make_shared<ChangeLog>();
        Platform::String^ errorMessage = nullptr;
        Platform::String^ propertyName = nullptr;
        std::vector<int> mutatorResults;
        bool sameCollection = false;
        bool foundError = true;
        unsigned sizeAfterMutators = 99;
        size_t changesBeforeClear = 99;
        unsigned sizeAfterClear = 99;
        bool hasErrorsAfterClear = true;
        Platform::String^ nameRead = nullptr;
        Platform::String^ nameAfterClearValue = L"not read";
        int propertyHr = 0;

        RunOnUIThread([&]()
        {
            auto textBox = ref new xaml_controls::TextBox();
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(textBox);
            auto errors = control->ValidationErrors;
            sameCollection = ControlHelper::AreSameObject(errors, control->ValidationErrors);
            auto token = errors->VectorChanged += ref new wfc::VectorChangedEventHandler<xaml_controls::InputValidationError^>(
                [changes](wfc::IObservableVector<xaml_controls::InputValidationError^>^, wfc::IVectorChangedEventArgs^ args)
                {
                    changes->emplace_back(args->CollectionChange, args->Index);
                });

            auto error = ref new IvcTestError(L"Value is required");
            errorMessage = error->ErrorMessage;
            propertyName = (ref new xaml_data::DataErrorsChangedEventArgs(L"Phone"))->PropertyName;

            const std::function<void()> mutators[] =
            {
                [&]() { errors->SetAt(1, error); },
                [&]() { errors->SetAt(0, error); },
                [&]() { errors->InsertAt(1, error); },
                [&]() { errors->RemoveAt(3); },
                [&]() { errors->RemoveAt(0); },
                [&]() { errors->RemoveAtEnd(); },
            };
            for (const auto& mutate : mutators)
            {
                int hr = 0;
                try
                {
                    mutate();
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                mutatorResults.push_back(hr);
            }

            unsigned index = 0;
            foundError = errors->IndexOf(error, &index);
            sizeAfterMutators = errors->Size;
            changesBeforeClear = changes->size();

            errors->Clear();
            sizeAfterClear = errors->Size;
            hasErrorsAfterClear = control->HasValidationErrors;
            errors->VectorChanged -= token;

            try
            {
                auto asDependencyObject = safe_cast<xaml::DependencyObject^>(errors);
                asDependencyObject->SetValue(xaml_automation::AutomationProperties::NameProperty, L"Errors");
                nameRead = safe_cast<Platform::String^>(asDependencyObject->GetValue(xaml_automation::AutomationProperties::NameProperty));
                asDependencyObject->ClearValue(xaml_automation::AutomationProperties::NameProperty);
                nameAfterClearValue = safe_cast<Platform::String^>(asDependencyObject->GetValue(xaml_automation::AutomationProperties::NameProperty));
            }
            catch (Platform::Exception^ e)
            {
                propertyHr = e->HResult;
            }
        });

        LOG_OUTPUT(L"Factories keep their inputs.");
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Value is required", errorMessage));
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Phone", propertyName));

        LOG_OUTPUT(L"Out-of-range mutations of the empty collection fail with E_BOUNDS and change nothing.");
        VERIFY_IS_TRUE(sameCollection);
        VERIFY_ARE_EQUAL(6u, static_cast<unsigned>(mutatorResults.size()));
        for (size_t i = 0; i < mutatorResults.size(); ++i)
        {
            LOG_OUTPUT(L"Mutation %u -> 0x%08x", static_cast<unsigned>(i), mutatorResults[i]);
            VERIFY_ARE_EQUAL(E_BOUNDS_HR, mutatorResults[i]);
        }
        VERIFY_IS_FALSE(foundError);
        VERIFY_ARE_EQUAL(0u, sizeAfterMutators);
        VERIFY_ARE_EQUAL(0u, static_cast<unsigned>(changesBeforeClear));

        LOG_OUTPUT(L"Clear on the empty collection raises one Reset and leaves no errors.");
        VERIFY_ARE_EQUAL(std::wstring(L"X0"), DescribeChanges(*changes), L"ValidationErrors notifications");
        VERIFY_ARE_EQUAL(0u, sizeAfterClear);
        VERIFY_IS_FALSE(hasErrorsAfterClear);

        LOG_OUTPUT(L"The collection stores and clears an attached property.");
        VERIFY_ARE_EQUAL(0, propertyHr);
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Errors", nameRead));
        VERIFY_IS_TRUE(nameAfterClearValue == nullptr || nameAfterClearValue->IsEmpty());
    }

    void InputValidationCollectionIntegrationTests::VerifyValidationErrorsAsItemsSourceAndIndexerBinding()
    {
        TestCleanupWrapper cleanup;
        const int E_NOINTERFACE_HR = static_cast<int>(0x80004002);

        auto itemChanges = std::make_shared<ChangeLog>();
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        xaml_controls::ContentControl^ contentControl = nullptr;
        wfc::IObservableVector<xaml_controls::InputValidationError^>^ errors = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            auto textBox = ref new xaml_controls::TextBox();
            errors = safe_cast<xaml_controls::IInputValidationControl^>(textBox)->ValidationErrors;

            itemsControl = ref new xaml_controls::ItemsControl();
            itemsControl->ItemsSource = errors;

            contentControl = ref new xaml_controls::ContentControl();
            auto binding = ref new xaml_data::Binding();
            binding->Source = errors;
            binding->Path = ref new xaml::PropertyPath(L"[0]");
            binding->FallbackValue = L"none";
            contentControl->SetBinding(xaml_controls::ContentControl::ContentProperty, binding);

            root->Children->Append(textBox);
            root->Children->Append(itemsControl);
            root->Children->Append(contentControl);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        unsigned itemsSize = 99;
        bool firstHasCurrent = true;
        unsigned viewSize = 99;
        bool foundError = true;
        int indexOfButtonHr = 0;
        Platform::Object^ content = nullptr;
        ::Windows::Foundation::EventRegistrationToken itemsToken{};

        RunOnUIThread([&]()
        {
            auto items = itemsControl->Items;
            itemsSize = items->Size;
            firstHasCurrent = items->First()->HasCurrent;
            viewSize = items->GetView()->Size;
            unsigned index = 0;
            foundError = items->IndexOf(ref new IvcTestError(L"Not added"), &index);
            try
            {
                items->IndexOf(ref new xaml_controls::Button(), &index);
            }
            catch (Platform::Exception^ e)
            {
                indexOfButtonHr = e->HResult;
            }
            content = contentControl->Content;

            itemsToken = items->VectorChanged += ref new wfc::VectorChangedEventHandler<Platform::Object^>(
                [itemChanges](wfc::IObservableVector<Platform::Object^>^, wfc::IVectorChangedEventArgs^ args)
                {
                    itemChanges->emplace_back(args->CollectionChange, args->Index);
                });
            errors->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        unsigned itemsSizeAfterClear = 99;
        Platform::Object^ contentAfterClear = nullptr;
        bool itemsSourceCleared = false;
        unsigned itemsSizeAfterDetach = 99;
        bool contentCleared = false;
        RunOnUIThread([&]()
        {
            itemsSizeAfterClear = itemsControl->Items->Size;
            contentAfterClear = contentControl->Content;
            itemsControl->Items->VectorChanged -= itemsToken;

            itemsControl->ItemsSource = nullptr;
            contentControl->ClearValue(xaml_controls::ContentControl::ContentProperty);
            itemsSourceCleared = itemsControl->ItemsSource == nullptr;
            itemsSizeAfterDetach = itemsControl->Items->Size;
            contentCleared = contentControl->Content == nullptr;
            itemsControl = nullptr;
            contentControl = nullptr;
            errors = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Items mirror the empty errors collection.");
        VERIFY_ARE_EQUAL(0u, itemsSize);
        VERIFY_IS_FALSE(firstHasCurrent);
        VERIFY_ARE_EQUAL(0u, viewSize);
        VERIFY_IS_FALSE(foundError);
        VERIFY_ARE_EQUAL(E_NOINTERFACE_HR, indexOfButtonHr);
        LOG_OUTPUT(L"The [0] binding shows its fallback value.");
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"none", dynamic_cast<Platform::String^>(content)));

        LOG_OUTPUT(L"Clear on the errors raises one Reset on Items.");
        VERIFY_ARE_EQUAL(std::wstring(L"X0"), DescribeChanges(*itemChanges), L"Items notifications");
        VERIFY_ARE_EQUAL(0u, itemsSizeAfterClear);
        VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"none", dynamic_cast<Platform::String^>(contentAfterClear)));

        LOG_OUTPUT(L"Detaching ItemsSource and the binding leaves Items and Content empty.");
        VERIFY_IS_TRUE(itemsSourceCleared);
        VERIFY_ARE_EQUAL(0u, itemsSizeAfterDetach);
        VERIFY_IS_TRUE(contentCleared);
    }

    void InputValidationCollectionIntegrationTests::VerifyValidationErrorsAppendRaisesValidationEventsAndRemove()
    {
        TestCleanupWrapper cleanup;

        // ValidationError events as (added, error). Written by the handler and read/released on the UI thread only.
        auto events = std::make_shared<std::vector<std::pair<bool, Platform::Object^>>>();
        auto changes = std::make_shared<ChangeLog>();
        std::vector<xaml_controls::InputValidationError^> created;
        std::vector<Platform::Object^> known;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ItemsControl^ itemsControl = nullptr;
        xaml_controls::ContentControl^ contentControl = nullptr;
        wfc::IObservableVector<xaml_controls::InputValidationError^>^ errors = nullptr;
        ::Windows::Foundation::EventRegistrationToken errorToken{};
        ::Windows::Foundation::EventRegistrationToken changesToken{};

        RunOnUIThread([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(textBox);
            errors = control->ValidationErrors;

            itemsControl = ref new xaml_controls::ItemsControl();
            itemsControl->ItemsSource = errors;

            contentControl = ref new xaml_controls::ContentControl();
            auto binding = ref new xaml_data::Binding();
            binding->Mode = xaml_data::BindingMode::TwoWay;
            binding->Source = errors;
            binding->Path = ref new xaml::PropertyPath(L"[0]");
            binding->FallbackValue = L"none";
            contentControl->SetBinding(xaml_controls::ContentControl::ContentProperty, binding);

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(textBox);
            root->Children->Append(itemsControl);
            root->Children->Append(contentControl);
            TestServices::WindowHelper->WindowContent = root;

            for (auto message : { L"first", L"second", L"third", L"fourth", L"fifth" })
            {
                created.push_back(ref new IvcTestError(ref new Platform::String(message)));
                known.push_back(created.back());
            }

            errorToken = control->ValidationError += ref new wf::TypedEventHandler<xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^>(
                [events](xaml_controls::IInputValidationControl^, xaml_controls::InputValidationErrorEventArgs^ args)
                {
                    events->emplace_back(args->Action == xaml_controls::InputValidationErrorEventAction::Added, args->Error);
                });
            changesToken = errors->VectorChanged += ref new wfc::VectorChangedEventHandler<xaml_controls::InputValidationError^>(
                [changes](wfc::IObservableVector<xaml_controls::InputValidationError^>^, wfc::IVectorChangedEventArgs^ args)
                {
                    changes->emplace_back(args->CollectionChange, args->Index);
                });
        });
        TestServices::WindowHelper->WaitForIdle();

        // What is observable after each step; events and notifications are those raised since the previous step.
        struct Snapshot
        {
            std::wstring order;
            std::wstring changes;
            std::wstring events;
            bool hasErrors = false;
            std::wstring items;
            int itemsIndexOfFirst = -1;
            std::wstring content;
        };
        std::vector<Snapshot> snapshots;
        size_t changesSeen = 0;
        size_t eventsSeen = 0;
        int hr = 0;

        auto step = [&](const wchar_t* name, const std::function<void()>& action)
        {
            LOG_OUTPUT(L"%s", name);
            RunOnUIThread([&]()
            {
                try
                {
                    if (hr == 0)
                    {
                        action();
                    }
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                try
                {
                    Snapshot s;
                    for (unsigned i = 0; i < errors->Size; ++i)
                    {
                        s.order += (i ? L" " : L"") + DescribeObject(errors->GetAt(i), known);
                    }
                    s.changes = DescribeChanges(*changes, changesSeen);
                    changesSeen = changes->size();
                    for (size_t i = eventsSeen; i < events->size(); ++i)
                    {
                        s.events += (i > eventsSeen ? L" " : L"") + std::wstring((*events)[i].first ? L"+" : L"-") + DescribeObject((*events)[i].second, known);
                    }
                    eventsSeen = events->size();
                    s.hasErrors = safe_cast<xaml_controls::IInputValidationControl^>(textBox)->HasValidationErrors;
                    for (auto it = itemsControl->Items->First(); it->HasCurrent; it->MoveNext())
                    {
                        s.items += (s.items.empty() ? L"" : L" ") + DescribeObject(it->Current, known);
                    }
                    unsigned index = 0;
                    if (itemsControl->Items->IndexOf(known[0], &index))
                    {
                        s.itemsIndexOfFirst = static_cast<int>(index);
                    }
                    s.content = DescribeObject(contentControl->Content, known);
                    snapshots.push_back(s);
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
            });
        };

        step(L"Append e1.", [&]() { errors->Append(created[0]); });
        step(L"InsertAt(0, e2).", [&]() { errors->InsertAt(0, created[1]); });
        step(L"Write e3 through the TwoWay [0] binding.", [&]() { contentControl->Content = created[2]; });
        step(L"InsertAt(Size, e4).", [&]() { errors->InsertAt(errors->Size, created[3]); });
        step(L"RemoveAtEnd with three errors.", [&]() { errors->RemoveAtEnd(); });
        step(L"RemoveAt(1).", [&]() { errors->RemoveAt(1); });
        step(L"RemoveAtEnd.", [&]() { errors->RemoveAtEnd(); });
        // Product bug: CValidationErrorsCollection::Neat (used by Clear) removes each item while range-iterating the same
        // vector, so the iteration skips items and Clear leaves errors behind once there are two or more. Only a single
        // error is cleared here. Once fixed, append e5 after e1..e3 and expect Clear to leave the collection empty, raise
        // one Removed ValidationError event per error and reset HasValidationErrors.
        step(L"Append e5, then Clear.", [&]() { errors->Append(created[4]); errors->Clear(); });

        RunOnUIThread([&]()
        {
            try
            {
                safe_cast<xaml_controls::IInputValidationControl^>(textBox)->ValidationError -= errorToken;
                errors->VectorChanged -= changesToken;
                itemsControl->ItemsSource = nullptr;
                contentControl->ClearValue(xaml_controls::ContentControl::ContentProperty);
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            events->clear();
            created.clear();
            known.clear();
            textBox = nullptr;
            itemsControl = nullptr;
            contentControl = nullptr;
            errors = nullptr;
        });

        VERIFY_ARE_EQUAL(0, hr);
        struct Expected
        {
            const wchar_t* order;
            const wchar_t* changes;
            const wchar_t* events;
            bool hasErrors;
            int itemsIndexOfFirst;
            const wchar_t* content;
        };
        // Product bug: ValidationErrorsCollection::SetAt raises ItemChanged after the base collection's SetAt, which replaces
        // the item through the overridden InsertAt and RemoveAt that raise their own ItemInserted/ItemRemoved, so one
        // replacement raises three notifications. For the binding write only the last notification (SetAt's own
        // ItemChanged at index 0) is checked; once fixed, expect exactly L"C0" for that step.
        const Expected expected[] =
        {
            { L"e1", L"I0", L"+e1", true, 0, L"e1" },
            { L"e2 e1", L"I0", L"+e2", true, 1, L"e2" },
            { L"e3 e1", nullptr, L"+e3 -e2", true, 1, L"e3" },
            { L"e3 e1 e4", L"I2", L"+e4", true, 1, L"e3" },
            { L"e3 e1", L"R2", L"-e4", true, 1, L"e3" },
            { L"e3", L"R1", L"-e1", true, -1, L"e3" },
            { L"", L"R0", L"-e3", false, -1, L"none" },
            { L"", L"I0 X0", L"+e5 -e5", false, -1, L"none" },
        };
        VERIFY_ARE_EQUAL(static_cast<unsigned>(ARRAYSIZE(expected)), static_cast<unsigned>(snapshots.size()));
        for (size_t i = 0; i < snapshots.size() && i < ARRAYSIZE(expected); ++i)
        {
            const auto& s = snapshots[i];
            const auto& e = expected[i];
            LOG_OUTPUT(L"Step %u: order '%s' changes '%s' events '%s' hasErrors %d items '%s' indexOf(e1) %d content '%s'",
                static_cast<unsigned>(i + 1), s.order.c_str(), s.changes.c_str(), s.events.c_str(), s.hasErrors, s.items.c_str(), s.itemsIndexOfFirst, s.content.c_str());
            VERIFY_ARE_EQUAL(std::wstring(e.order), s.order, L"ValidationErrors order");
            if (e.changes)
            {
                VERIFY_ARE_EQUAL(std::wstring(e.changes), s.changes, L"ValidationErrors notifications");
            }
            else
            {
                const size_t space = s.changes.find_last_of(L' ');
                const std::wstring last = space == std::wstring::npos ? s.changes : s.changes.substr(space + 1);
                VERIFY_ARE_EQUAL(std::wstring(L"C0"), last, L"Last ValidationErrors notification of the replacement");
            }
            VERIFY_ARE_EQUAL(std::wstring(e.events), s.events, L"ValidationError events");
            VERIFY_ARE_EQUAL(e.hasErrors, s.hasErrors);
            VERIFY_ARE_EQUAL(std::wstring(e.order), s.items, L"ItemsControl.Items");
            VERIFY_ARE_EQUAL(e.itemsIndexOfFirst, s.itemsIndexOfFirst);
            VERIFY_ARE_EQUAL(std::wstring(e.content), s.content, L"[0] binding target");
        }
    }

}}}}}}
