// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <algorithm>
#include <climits>
#include <memory>
#include <string>
#include "PropertyMetadataFactoryIntegrationTests.h"

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>

using namespace Platform;
using namespace Microsoft::WRL;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    // App-derived metadata with a member of its own. Constructing it composes the XAML PropertyMetadata
    // implementation with this outer object.
    ref class PmfLabeledPropertyMetadata sealed : public ::Microsoft::UI::Xaml::PropertyMetadata
    {
    public:
        PmfLabeledPropertyMetadata(Object^ defaultValue, String^ label)
            : ::Microsoft::UI::Xaml::PropertyMetadata(defaultValue)
            , m_label(label)
        {
        }

        PmfLabeledPropertyMetadata(Object^ defaultValue, ::Microsoft::UI::Xaml::PropertyChangedCallback^ changedCallback, String^ label)
            : ::Microsoft::UI::Xaml::PropertyMetadata(defaultValue, changedCallback)
            , m_label(label)
        {
        }

        property String^ Label
        {
            String^ get() { return m_label; }
        }

    private:
        String^ m_label;
    };

    namespace
    {
        const int c_factoryDefault = 7;

        enum class ValueKind
        {
            Int32,
            Text,
            Null,
        };

        // Records the calls of a default-value factory. Factories and change callbacks stay registered with
        // process-wide dependency properties, so they only capture this shared state by value.
        struct PmfFactoryLog
        {
            int calls = 0;
        };

        // Records the calls of a PropertyChangedCallback. Sender and property are kept as non-owning identities
        // and are only compared while the test still holds the objects.
        struct PmfChangeLog
        {
            int calls = 0;
            bool oldIsInt32 = false;
            bool newIsInt32 = false;
            int oldValue = INT_MIN;
            int newValue = INT_MIN;
            IUnknown* sender = nullptr;
            IUnknown* property = nullptr;
        };

        // Non-owning COM identity, for identity comparisons while the object is alive.
        IUnknown* IdentityOf(Object^ object)
        {
            if (object == nullptr)
            {
                return nullptr;
            }

            ComPtr<IUnknown> identity;
            if (FAILED(reinterpret_cast<IInspectable*>(object)->QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(identity.GetAddressOf()))))
            {
                return nullptr;
            }
            return identity.Get();
        }

        bool TryGetInt32(Object^ value, int* result)
        {
            auto box = dynamic_cast<IBox<int>^>(value);
            if (box == nullptr)
            {
                return false;
            }
            *result = box->Value;
            return true;
        }

        Object^ MakeValue(ValueKind kind, int number, const wchar_t* text)
        {
            switch (kind)
            {
            case ValueKind::Int32:
            {
                Object^ boxed = number;
                return boxed;
            }
            case ValueKind::Text:
                return ref new String(text);
            default:
                return nullptr;
            }
        }

        void VerifyValue(const wchar_t* what, ValueKind kind, int expectedNumber, const wchar_t* expectedText, Object^ actual)
        {
            LOG_OUTPUT(L"Checking %s.", what);
            switch (kind)
            {
            case ValueKind::Int32:
            {
                int actualNumber = INT_MIN;
                VERIFY_IS_TRUE(TryGetInt32(actual, &actualNumber), L"Expected a boxed Int32.");
                VERIFY_ARE_EQUAL(expectedNumber, actualNumber);
                break;
            }
            case ValueKind::Text:
            {
                auto propertyValue = dynamic_cast<::Windows::Foundation::IPropertyValue^>(actual);
                VERIFY_IS_NOT_NULL(propertyValue, L"Expected a boxed String.");
                VERIFY_IS_TRUE(propertyValue->Type == ::Windows::Foundation::PropertyType::String, L"Expected a boxed String.");
                VERIFY_ARE_EQUAL(std::wstring(expectedText), std::wstring(propertyValue->GetString()->Data()));
                break;
            }
            default:
                VERIFY_IS_NULL(actual, L"Expected null.");
                break;
            }
        }

        ::Microsoft::UI::Xaml::CreateDefaultValueCallback^ MakeFactory(const std::shared_ptr<PmfFactoryLog>& log)
        {
            return ref new ::Microsoft::UI::Xaml::CreateDefaultValueCallback([log]() -> Object^
            {
                ++log->calls;
                Object^ value = c_factoryDefault;
                return value;
            });
        }

        ::Microsoft::UI::Xaml::PropertyChangedCallback^ MakeChangeRecorder(const std::shared_ptr<PmfChangeLog>& log)
        {
            return ref new ::Microsoft::UI::Xaml::PropertyChangedCallback([log](DependencyObject^ sender, DependencyPropertyChangedEventArgs^ args)
            {
                ++log->calls;
                log->sender = IdentityOf(sender);
                log->property = IdentityOf(args->Property);
                log->oldIsInt32 = TryGetInt32(args->OldValue, &log->oldValue);
                log->newIsInt32 = TryGetInt32(args->NewValue, &log->newValue);
            });
        }

        void VerifyLastChange(const PmfChangeLog& log, int expectedCalls, int expectedOld, int expectedNew, Object^ expectedSender, DependencyProperty^ expectedProperty)
        {
            VERIFY_ARE_EQUAL(expectedCalls, log.calls, L"Unexpected number of change callbacks.");
            VERIFY_IS_TRUE(log.oldIsInt32, L"OldValue must be a boxed Int32.");
            VERIFY_ARE_EQUAL(expectedOld, log.oldValue, L"Unexpected OldValue.");
            VERIFY_IS_TRUE(log.newIsInt32, L"NewValue must be a boxed Int32.");
            VERIFY_ARE_EQUAL(expectedNew, log.newValue, L"Unexpected NewValue.");
            VERIFY_IS_TRUE(log.sender == IdentityOf(expectedSender), L"The callback sender must be the changed object.");
            VERIFY_IS_TRUE(log.property == IdentityOf(expectedProperty), L"The callback must report the changed property.");
        }

        // IInspectable::GetIids must list the public IPropertyMetadata interface, and every listed interface must be queryable.
        void VerifyMetadataGetIids(Object^ metadata)
        {
            auto inspectable = reinterpret_cast<IInspectable*>(metadata);
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(inspectable->GetIids(&count, &iids));
            std::unique_ptr<IID, decltype(&CoTaskMemFree)> iidsHolder(iids, &CoTaskMemFree);
            VERIFY_IS_NOT_NULL(iids);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(count, 1ul);

            for (ULONG i = 0; i < count; ++i)
            {
                ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(queried.GetAddressOf())));
                VERIFY_IS_NOT_NULL(queried.Get());
            }

            const IID expected = __uuidof(ABI::Microsoft::UI::Xaml::IPropertyMetadata);
            VERIFY_IS_TRUE(std::find(iids, iids + count, expected) != iids + count, L"GetIids must list IPropertyMetadata.");
        }

        void FailOnUnexpectedException(Exception^ e)
        {
            std::wstring message;
            if (e->Message != nullptr)
            {
                message = e->Message->Data();
            }
            LOG_OUTPUT(L"Unexpected exception 0x%08X: %s", static_cast<unsigned int>(e->HResult), message.c_str());
            VERIFY_FAIL(L"Unexpected exception from the property system.");
        }
    }

    bool PropertyMetadataFactoryIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PropertyMetadataFactoryIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PropertyMetadataFactoryIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PropertyMetadataFactoryIntegrationTests::VerifyCreateWithDefaultValue()
    {
        TestCleanupWrapper cleanup;

        // Dependency property registrations are process-wide, so every case uses its own property name.
        struct DefaultValueCase
        {
            const wchar_t* propertyName;
            Platform::Type^ propertyType;
            ValueKind defaultKind;
            int defaultNumber;
            const wchar_t* defaultText;
            ValueKind otherKind;
            int otherNumber;
            const wchar_t* otherText;
        };

        RunOnUIThread([&]()
        {
            try
            {
                const DefaultValueCase cases[] =
                {
                    { L"PropertyMetadataFactoryIntegrationTests_Int32Default", int::typeid, ValueKind::Int32, 42, nullptr, ValueKind::Int32, -3, nullptr },
                    { L"PropertyMetadataFactoryIntegrationTests_StringDefault", String::typeid, ValueKind::Text, 0, L"DefaultText", ValueKind::Text, 0, L"OtherText" },
                    { L"PropertyMetadataFactoryIntegrationTests_NullObjectDefault", Object::typeid, ValueKind::Null, 0, nullptr, ValueKind::Int32, 5, nullptr },
                };

                for (const auto& testCase : cases)
                {
                    LOG_OUTPUT(L"Case %s.", testCase.propertyName);
                    Object^ defaultValue = MakeValue(testCase.defaultKind, testCase.defaultNumber, testCase.defaultText);
                    Object^ otherValue = MakeValue(testCase.otherKind, testCase.otherNumber, testCase.otherText);

                    auto metadata = PropertyMetadata::Create(defaultValue);
                    VERIFY_IS_NOT_NULL(metadata);
                    VERIFY_IS_NULL(metadata->CreateDefaultValueCallback, L"Metadata created from a value has no default-value factory.");
                    VerifyValue(L"metadata DefaultValue", testCase.defaultKind, testCase.defaultNumber, testCase.defaultText, metadata->DefaultValue);

                    auto dp = DependencyProperty::RegisterAttached(ref new String(testCase.propertyName), testCase.propertyType, Border::typeid, metadata);
                    VERIFY_IS_NOT_NULL(dp);

                    auto registeredMetadata = dp->GetMetadata(Border::typeid);
                    VERIFY_IS_NOT_NULL(registeredMetadata);
                    VerifyValue(L"registered metadata DefaultValue", testCase.defaultKind, testCase.defaultNumber, testCase.defaultText, registeredMetadata->DefaultValue);

                    auto owner = ref new Border();
                    VerifyValue(L"value of a fresh owner", testCase.defaultKind, testCase.defaultNumber, testCase.defaultText, owner->GetValue(dp));

                    owner->SetValue(dp, otherValue);
                    VerifyValue(L"value after SetValue", testCase.otherKind, testCase.otherNumber, testCase.otherText, owner->GetValue(dp));

                    owner->ClearValue(dp);
                    VerifyValue(L"value after ClearValue", testCase.defaultKind, testCase.defaultNumber, testCase.defaultText, owner->GetValue(dp));

                    VerifyValue(L"value of another fresh owner", testCase.defaultKind, testCase.defaultNumber, testCase.defaultText, (ref new Border())->GetValue(dp));
                }
            }
            catch (Exception^ e)
            {
                FailOnUnexpectedException(e);
            }
        });
    }

    void PropertyMetadataFactoryIntegrationTests::VerifyCreateWithDefaultValueCallback()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([&]()
        {
            try
            {
                {
                    LOG_OUTPUT(L"Create(factory): the metadata exposes the factory, and a registered property takes its default from it.");
                    auto factoryLog = std::make_shared<PmfFactoryLog>();
                    auto factory = MakeFactory(factoryLog);

                    auto metadata = PropertyMetadata::Create(factory);
                    VERIFY_IS_NOT_NULL(metadata);
                    VERIFY_IS_NULL(metadata->DefaultValue, L"Metadata created from a factory has no fixed default value.");
                    // The metadata exposes a callback that runs the supplied factory (the delegate object itself may be a wrapper).
                    VERIFY_IS_NOT_NULL(metadata->CreateDefaultValueCallback, L"The metadata must expose a default-value factory.");

                    int factoryValue = INT_MIN;
                    int callsBeforeInvoke = factoryLog->calls;
                    VERIFY_IS_TRUE(TryGetInt32(metadata->CreateDefaultValueCallback->Invoke(), &factoryValue));
                    VERIFY_ARE_EQUAL(c_factoryDefault, factoryValue);
                    VERIFY_ARE_EQUAL(callsBeforeInvoke + 1, factoryLog->calls, L"Invoking the exposed callback must run the supplied factory.");

                    auto dp = DependencyProperty::RegisterAttached(L"PropertyMetadataFactoryIntegrationTests_FactoryDefault", int::typeid, Border::typeid, metadata);
                    VERIFY_IS_NOT_NULL(dp);
                    VERIFY_IS_NOT_NULL(dp->GetMetadata(Border::typeid));

                    auto owner = ref new Border();
                    int callsBefore = factoryLog->calls;
                    int ownerValue = INT_MIN;
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &ownerValue));
                    VERIFY_ARE_EQUAL(c_factoryDefault, ownerValue, L"A fresh owner must report the factory-produced default.");
                    VERIFY_IS_GREATER_THAN(factoryLog->calls, callsBefore, L"The default value must come from the factory.");

                    owner->SetValue(dp, 3);
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &ownerValue));
                    VERIFY_ARE_EQUAL(3, ownerValue);

                    owner->ClearValue(dp);
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &ownerValue));
                    VERIFY_ARE_EQUAL(c_factoryDefault, ownerValue, L"ClearValue must restore the factory-produced default.");

                    VerifyMetadataGetIids(metadata);
                }

                {
                    LOG_OUTPUT(L"Create(factory, changedCallback): the change callback reports the factory default as the old value.");
                    auto factoryLog = std::make_shared<PmfFactoryLog>();
                    auto changeLog = std::make_shared<PmfChangeLog>();
                    auto factory = MakeFactory(factoryLog);

                    auto metadata = PropertyMetadata::Create(factory, MakeChangeRecorder(changeLog));
                    VERIFY_IS_NOT_NULL(metadata);
                    VERIFY_IS_NULL(metadata->DefaultValue);
                    VERIFY_IS_NOT_NULL(metadata->CreateDefaultValueCallback, L"The metadata must expose a default-value factory.");
                    {
                        int exposedValue = INT_MIN;
                        int callsBeforeInvoke = factoryLog->calls;
                        VERIFY_IS_TRUE(TryGetInt32(metadata->CreateDefaultValueCallback->Invoke(), &exposedValue));
                        VERIFY_ARE_EQUAL(c_factoryDefault, exposedValue);
                        VERIFY_ARE_EQUAL(callsBeforeInvoke + 1, factoryLog->calls, L"Invoking the exposed callback must run the supplied factory.");
                    }

                    auto dp = DependencyProperty::RegisterAttached(L"PropertyMetadataFactoryIntegrationTests_FactoryDefaultWithCallback", int::typeid, Border::typeid, metadata);
                    VERIFY_IS_NOT_NULL(dp);

                    auto owner = ref new Border();
                    int ownerValue = INT_MIN;
                    int callsBeforeRead = factoryLog->calls;
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &ownerValue));
                    VERIFY_ARE_EQUAL(c_factoryDefault, ownerValue);
                    VERIFY_IS_GREATER_THAN(factoryLog->calls, callsBeforeRead, L"The default value must come from the factory.");
                    VERIFY_ARE_EQUAL(0, changeLog->calls, L"Reading the default must not raise a change.");

                    owner->SetValue(dp, 11);
                    VerifyLastChange(*changeLog, 1, c_factoryDefault, 11, owner, dp);

                    owner->ClearValue(dp);
                    VerifyLastChange(*changeLog, 2, 11, c_factoryDefault, owner, dp);
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &ownerValue));
                    VERIFY_ARE_EQUAL(c_factoryDefault, ownerValue);
                }

                {
                    LOG_OUTPUT(L"Both factory overloads reject a null factory.");
                    ::Microsoft::UI::Xaml::CreateDefaultValueCallback^ nullFactory = nullptr;
                    auto changeLog = std::make_shared<PmfChangeLog>();

                    for (int withCallback = 0; withCallback <= 1; ++withCallback)
                    {
                        LOG_OUTPUT(L"Create(null factory%s).", withCallback ? L", changedCallback" : L"");
                        PropertyMetadata^ metadata = nullptr;
                        bool threw = false;
                        HRESULT hr = S_OK;
                        std::wstring message;
                        try
                        {
                            metadata = withCallback
                                ? PropertyMetadata::Create(nullFactory, MakeChangeRecorder(changeLog))
                                : PropertyMetadata::Create(nullFactory);
                        }
                        catch (Exception^ e)
                        {
                            threw = true;
                            hr = static_cast<HRESULT>(e->HResult);
                            if (e->Message != nullptr)
                            {
                                message = e->Message->Data();
                            }
                        }

                        LOG_OUTPUT(L"Error message: %s", message.c_str());
                        VERIFY_IS_TRUE(threw, L"A null factory must be rejected.");
                        VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
                        VERIFY_IS_NULL(metadata);
                    }
                    VERIFY_ARE_EQUAL(0, changeLog->calls);
                }
            }
            catch (Exception^ e)
            {
                FailOnUnexpectedException(e);
            }
        });
    }

    void PropertyMetadataFactoryIntegrationTests::VerifyDerivedPropertyMetadataRegistration()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            try
            {
                const int derivedDefault = 23;

                {
                    LOG_OUTPUT(L"A derived metadata keeps its identity, base default value and own member.");
                    Object^ defaultValue = derivedDefault;
                    auto labeled = ref new PmfLabeledPropertyMetadata(defaultValue, L"LabeledDefault");
                    ::Microsoft::UI::Xaml::PropertyMetadata^ asBase = labeled;

                    VERIFY_IS_TRUE(IdentityOf(asBase) == IdentityOf(labeled), L"The base view must be the same object.");
                    auto roundTripped = dynamic_cast<PmfLabeledPropertyMetadata^>(static_cast<Object^>(asBase));
                    VERIFY_IS_NOT_NULL(roundTripped, L"Casting the base view back must yield the derived object.");
                    VERIFY_IS_TRUE(IdentityOf(roundTripped) == IdentityOf(labeled));

                    int value = INT_MIN;
                    VERIFY_IS_TRUE(TryGetInt32(asBase->DefaultValue, &value));
                    VERIFY_ARE_EQUAL(derivedDefault, value);
                    VERIFY_IS_NULL(asBase->CreateDefaultValueCallback);
                    VERIFY_ARE_EQUAL(std::wstring(L"LabeledDefault"), std::wstring(labeled->Label->Data()));

                    auto dp = DependencyProperty::RegisterAttached(L"PropertyMetadataFactoryIntegrationTests_DerivedDefault", int::typeid, Border::typeid, labeled);
                    VERIFY_IS_NOT_NULL(dp);

                    auto registeredMetadata = dp->GetMetadata(Border::typeid);
                    VERIFY_IS_NOT_NULL(registeredMetadata);
                    VERIFY_IS_TRUE(TryGetInt32(registeredMetadata->DefaultValue, &value));
                    VERIFY_ARE_EQUAL(derivedDefault, value, L"The registered default must be the derived metadata's value.");

                    auto owner = ref new Border();
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &value));
                    VERIFY_ARE_EQUAL(derivedDefault, value, L"A fresh owner must report the derived metadata's default.");

                    owner->SetValue(dp, 5);
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &value));
                    VERIFY_ARE_EQUAL(5, value);
                    owner->ClearValue(dp);
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &value));
                    VERIFY_ARE_EQUAL(derivedDefault, value);

                    LOG_OUTPUT(L"Registration and use leave the derived metadata unchanged.");
                    VERIFY_IS_TRUE(TryGetInt32(labeled->DefaultValue, &value));
                    VERIFY_ARE_EQUAL(derivedDefault, value);
                    VERIFY_ARE_EQUAL(std::wstring(L"LabeledDefault"), std::wstring(labeled->Label->Data()));
                }

                {
                    LOG_OUTPUT(L"A derived metadata constructed with a change callback raises it for its property.");
                    auto changeLog = std::make_shared<PmfChangeLog>();
                    Object^ defaultValue = derivedDefault;
                    auto labeled = ref new PmfLabeledPropertyMetadata(defaultValue, MakeChangeRecorder(changeLog), L"LabeledWithCallback");
                    VERIFY_ARE_EQUAL(std::wstring(L"LabeledWithCallback"), std::wstring(labeled->Label->Data()));

                    auto dp = DependencyProperty::RegisterAttached(L"PropertyMetadataFactoryIntegrationTests_DerivedDefaultWithCallback", int::typeid, Border::typeid, labeled);
                    VERIFY_IS_NOT_NULL(dp);

                    auto owner = ref new Border();
                    int value = INT_MIN;
                    VERIFY_IS_TRUE(TryGetInt32(owner->GetValue(dp), &value));
                    VERIFY_ARE_EQUAL(derivedDefault, value);
                    VERIFY_ARE_EQUAL(0, changeLog->calls);

                    owner->SetValue(dp, 9);
                    VerifyLastChange(*changeLog, 1, derivedDefault, 9, owner, dp);
                }
            }
            catch (Exception^ e)
            {
                FailOnUnexpectedException(e);
            }
        });
    }

} } } } } }
