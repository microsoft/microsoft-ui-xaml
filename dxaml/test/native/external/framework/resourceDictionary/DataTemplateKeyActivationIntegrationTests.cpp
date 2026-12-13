// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include "DataTemplateKeyActivationIntegrationTests.h"

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

    // A plain app object used as the controlling outer object in ABI factory calls.
    ref class DataTemplateKeyAggregationOuter sealed
    {
    };

    namespace
    {
        using AbiDataTemplateKey = ABI::Microsoft::UI::Xaml::IDataTemplateKey;
        using AbiDataTemplateKeyFactory = ABI::Microsoft::UI::Xaml::IDataTemplateKeyFactory;
        using TypeName = ::Windows::UI::Xaml::Interop::TypeName;

        uintptr_t GetIdentity(IUnknown* object)
        {
            Microsoft::WRL::ComPtr<IUnknown> identity;
            if (object == nullptr || FAILED(object->QueryInterface(IID_PPV_ARGS(&identity))))
            {
                return 0;
            }

            return reinterpret_cast<uintptr_t>(identity.Get());
        }

        uintptr_t GetIdentity(Platform::Object^ object)
        {
            return object == nullptr ? 0 : GetIdentity(reinterpret_cast<IUnknown*>(reinterpret_cast<IInspectable*>(object)));
        }

        Platform::Object^ BoxTypeName(TypeName typeName)
        {
            return ref new Platform::Box<TypeName>(typeName);
        }

        // True when the object is a boxed TypeName with the expected name and kind.
        bool IsBoxedTypeName(Platform::Object^ value, TypeName expected)
        {
            auto boxed = dynamic_cast<Platform::IBox<TypeName>^>(value);
            if (boxed == nullptr)
            {
                LOG_OUTPUT(L"  the value is not a boxed TypeName");
                return false;
            }

            TypeName actual = boxed->Value;
            LOG_OUTPUT(L"  boxed TypeName '%s' (kind %d), expected '%s' (kind %d)",
                actual.Name != nullptr ? actual.Name->Data() : L"",
                static_cast<int>(actual.Kind),
                expected.Name != nullptr ? expected.Name->Data() : L"",
                static_cast<int>(expected.Kind));
            return actual.Name == expected.Name && actual.Kind == expected.Kind;
        }
    }

    bool DataTemplateKeyActivationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DataTemplateKeyActivationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DataTemplateKeyActivationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DataTemplateKeyActivationIntegrationTests::FactoryCreateInstanceWithTypeReturnsInnerObject()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            try
            {
                Microsoft::WRL::ComPtr<AbiDataTemplateKeyFactory> factory;
                VERIFY_SUCCEEDED(::RoGetActivationFactory(
                    Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.DataTemplateKey").Get(),
                    IID_PPV_ARGS(&factory)));
                VERIFY_IS_NOT_NULL(factory.Get());

                const TypeName buttonType = ::Microsoft::UI::Xaml::Controls::Button::typeid;
                const TypeName textBlockType = ::Microsoft::UI::Xaml::Controls::TextBlock::typeid;
                Platform::Object^ boxedButtonType = BoxTypeName(buttonType);

                LOG_OUTPUT(L"Without an outer object, the factory returns the inner object and the instance.");
                Microsoft::WRL::ComPtr<IInspectable> inner;
                Microsoft::WRL::ComPtr<AbiDataTemplateKey> instance;
                VERIFY_SUCCEEDED(factory->CreateInstanceWithType(
                    reinterpret_cast<IInspectable*>(boxedButtonType), nullptr, &inner, &instance));
                VERIFY_IS_NOT_NULL(inner.Get());
                VERIFY_IS_NOT_NULL(instance.Get());
                VERIFY_ARE_EQUAL(GetIdentity(inner.Get()), GetIdentity(instance.Get()), L"The inner object is the instance.");

                Microsoft::WRL::ComPtr<AbiDataTemplateKey> innerAsKey;
                VERIFY_SUCCEEDED(inner.As(&innerAsKey));
                VERIFY_ARE_EQUAL(GetIdentity(instance.Get()), GetIdentity(innerAsKey.Get()));

                Microsoft::WRL::ComPtr<IInspectable> abiDataType;
                VERIFY_SUCCEEDED(instance->get_DataType(&abiDataType));
                VERIFY_IS_NOT_NULL(abiDataType.Get());
                Platform::Object^ dataType = reinterpret_cast<Platform::Object^>(abiDataType.Get());
                VERIFY_IS_TRUE(IsBoxedTypeName(dataType, buttonType), L"DataType is the TypeName passed to the factory.");

                DataTemplateKey^ key = reinterpret_cast<DataTemplateKey^>(instance.Get());
                VERIFY_IS_TRUE(IsBoxedTypeName(key->DataType, buttonType), L"The projected DataType matches.");

                LOG_OUTPUT(L"The key works as a ResourceDictionary key.");
                auto dictionary = ref new ResourceDictionary();
                auto dataTemplate = ref new DataTemplate();
                dictionary->Insert(key, dataTemplate);
                VERIFY_ARE_EQUAL(1u, dictionary->Size);

                auto sameTypeKey = ref new DataTemplateKey(BoxTypeName(buttonType));
                auto otherTypeKey = ref new DataTemplateKey(BoxTypeName(textBlockType));
                VERIFY_IS_TRUE(dictionary->HasKey(key));
                VERIFY_IS_TRUE(dictionary->HasKey(sameTypeKey), L"Keys for the same data type match.");
                VERIFY_IS_FALSE(dictionary->HasKey(otherTypeKey), L"Keys for another data type do not match.");
                VERIFY_ARE_EQUAL(GetIdentity(dataTemplate), GetIdentity(dictionary->Lookup(sameTypeKey)));

                LOG_OUTPUT(L"Invalid arguments are rejected without returning an instance.");
                {
                    Microsoft::WRL::ComPtr<IInspectable> rejectedInner;
                    Microsoft::WRL::ComPtr<AbiDataTemplateKey> rejectedInstance;
                    const HRESULT hr = factory->CreateInstanceWithType(nullptr, nullptr, &rejectedInner, &rejectedInstance);
                    LOG_OUTPUT(L"  null data type: 0x%08X", static_cast<unsigned int>(hr));
                    VERIFY_IS_TRUE(FAILED(hr));
                    VERIFY_IS_NULL(rejectedInner.Get());
                    VERIFY_IS_NULL(rejectedInstance.Get());
                }
                {
                    Microsoft::WRL::ComPtr<IInspectable> rejectedInner;
                    const HRESULT hr = factory->CreateInstanceWithType(
                        reinterpret_cast<IInspectable*>(boxedButtonType), nullptr, &rejectedInner, nullptr);
                    LOG_OUTPUT(L"  null instance out-pointer: 0x%08X", static_cast<unsigned int>(hr));
                    VERIFY_IS_TRUE(FAILED(hr));
                    VERIFY_IS_NULL(rejectedInner.Get());
                }
                {
                    auto outer = ref new DataTemplateKeyAggregationOuter();
                    Microsoft::WRL::ComPtr<AbiDataTemplateKey> rejectedInstance;
                    const HRESULT hr = factory->CreateInstanceWithType(
                        reinterpret_cast<IInspectable*>(boxedButtonType), reinterpret_cast<IInspectable*>(outer), nullptr, &rejectedInstance);
                    LOG_OUTPUT(L"  outer object without an inner out-pointer: 0x%08X", static_cast<unsigned int>(hr));
                    VERIFY_IS_TRUE(FAILED(hr));
                    VERIFY_IS_NULL(rejectedInstance.Get());
                }
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Unexpected exception 0x%08X: %s",
                    static_cast<unsigned int>(e->HResult),
                    e->Message != nullptr ? e->Message->Data() : L"<no message>");
                VERIFY_FAIL(L"A product call threw unexpectedly.");
            }
        });
    }

} } } } }
