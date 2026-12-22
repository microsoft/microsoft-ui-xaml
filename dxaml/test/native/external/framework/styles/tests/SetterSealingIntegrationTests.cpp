// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <cmath>
#include <functional>
#include <string>
#include <vector>
#include "SetterSealingIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Styles {

    namespace
    {
        // HRESULT of a Setter or SetterBaseCollection operation that is not valid for the setter's state.
        const HRESULT c_invalidOperation = static_cast<HRESULT>(0x800F1000);

        struct CallResult
        {
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
        };

        template <typename TAction>
        CallResult InvokeAndCapture(const TAction& action)
        {
            CallResult result;
            try
            {
                action();
            }
            catch (Exception^ e)
            {
                result.threw = true;
                result.hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    result.message = e->Message->Data();
                }
            }
            return result;
        }

        bool AreSameObject(Object^ first, Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }

            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }
    }

    bool SetterSealingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SetterSealingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SetterSealingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SetterSealingIntegrationTests::SetterMutationRulesAreEnforced()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        LOG_OUTPUT(L"A setter in a Style's Setters is sealed and rejects changes.");
        RunOnUIThread([&]()
        {
            auto setter = ref new Setter(FrameworkElement::WidthProperty, 5.0);
            VERIFY_IS_FALSE(setter->IsSealed);

            // Before it is added to a style the setter can still be changed.
            auto unsealedChange = InvokeAndCapture([&]()
            {
                setter->Value = 10.0;
            });
            LOG_OUTPUT(L"Changing Value of an unsealed setter: threw=%d hr=0x%08x", unsealedChange.threw ? 1 : 0, unsealedChange.hr);
            VERIFY_IS_FALSE(unsealedChange.threw, L"An unsealed setter accepts a new Value.");

            auto style = ref new Style(::Windows::UI::Xaml::Interop::TypeName(Border::typeid));
            style->Setters->Append(setter);
            LOG_OUTPUT(L"After Append: setter IsSealed=%d, style IsSealed=%d", setter->IsSealed ? 1 : 0, style->IsSealed ? 1 : 0);
            VERIFY_IS_TRUE(setter->IsSealed, L"Adding a setter to a Style's Setters seals the setter.");

            struct Mutation
            {
                const wchar_t* name;
                std::function<void()> apply;
            };

            const std::vector<Mutation> mutations =
            {
                { L"Value", [&]() { setter->Value = 20.0; } },
                { L"Property", [&]() { setter->Property = FrameworkElement::HeightProperty; } },
                { L"Target", [&]() { setter->Target = ref new TargetPropertyPath(FrameworkElement::HeightProperty); } },
            };

            for (const auto& mutation : mutations)
            {
                auto result = InvokeAndCapture(mutation.apply);
                LOG_OUTPUT(L"Changing %s of a sealed setter: threw=%d hr=0x%08x message=%s",
                    mutation.name, result.threw ? 1 : 0, result.hr, result.message.c_str());
                VERIFY_IS_TRUE(result.threw, mutation.name);
                VERIFY_ARE_EQUAL(E_ACCESSDENIED, result.hr, mutation.name);
            }

            VERIFY_IS_TRUE(AreSameObject(FrameworkElement::WidthProperty, setter->Property), L"The rejected Property change must leave Property unchanged.");
            VERIFY_IS_NULL(setter->Target, L"The rejected Target change must leave Target unset.");
            auto value = setter->Value;
            VERIFY_IS_NOT_NULL(value);
            const double storedValue = safe_cast<double>(value);
            LOG_OUTPUT(L"Setter Value after rejected changes: %f", storedValue);
            VERIFY_ARE_EQUAL(10.0, storedValue, L"The rejected Value change must leave Value unchanged.");

            // The style still applies the original setter.
            auto border = ref new Border();
            border->Style = style;
            LOG_OUTPUT(L"Styled Border: Width=%f Height=%f", border->Width, border->Height);
            VERIFY_ARE_EQUAL(10.0, border->Width);
            VERIFY_IS_TRUE(std::isnan(border->Height), L"The style must not set Height.");
        });

        LOG_OUTPUT(L"A setter with both Property and Target is ambiguous.");
        RunOnUIThread([&]()
        {
            auto setter = ref new Setter();
            setter->Property = FrameworkElement::WidthProperty;
            setter->Target = ref new TargetPropertyPath(FrameworkElement::WidthProperty);
            setter->Value = 10.0;

            Object^ readValue = nullptr;
            auto readResult = InvokeAndCapture([&]()
            {
                readValue = setter->Value;
            });
            LOG_OUTPUT(L"Reading Value: threw=%d hr=0x%08x message=%s", readResult.threw ? 1 : 0, readResult.hr, readResult.message.c_str());
            VERIFY_IS_TRUE(readResult.threw, L"Reading the Value of a setter with both Property and Target must fail.");
            VERIFY_ARE_EQUAL(c_invalidOperation, readResult.hr);
            VERIFY_IS_NULL(readValue);

            auto collection = ref new SetterBaseCollection();
            auto appendResult = InvokeAndCapture([&]()
            {
                collection->Append(setter);
            });
            LOG_OUTPUT(L"Appending to a SetterBaseCollection: threw=%d hr=0x%08x message=%s", appendResult.threw ? 1 : 0, appendResult.hr, appendResult.message.c_str());
            VERIFY_IS_TRUE(appendResult.threw, L"A setter with both Property and Target must not be accepted by a SetterBaseCollection.");
            VERIFY_ARE_EQUAL(c_invalidOperation, appendResult.hr);
            // Both operations fail for the same reason, so they report the same diagnosis (no wording is assumed).
            VERIFY_IS_FALSE(readResult.message.empty());
            VERIFY_IS_TRUE(readResult.message == appendResult.message, L"Reading the Value and appending the setter must report the same ambiguity diagnosis.");
            VERIFY_ARE_EQUAL(0u, collection->Size, L"The rejected setter must not be added.");
            VERIFY_IS_FALSE(setter->IsSealed, L"The rejected setter must not be sealed.");
        });
    }

} } } } } }
