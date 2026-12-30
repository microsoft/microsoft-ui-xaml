// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <cmath>
#include <string>
#include <vector>
#include "MetadataTypeNameEdgeIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#pragma warning(push)
#pragma warning(disable: 4100) // Unreferenced parameters are legal for formal interface implementations.

namespace MetadataTypeNameEdgeTestTypes
{
    // Records the arguments of the Convert calls it receives.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class TargetTypeRecordingConverter sealed : public Microsoft::UI::Xaml::Data::IValueConverter
    {
    public:
        TargetTypeRecordingConverter()
            : m_callCount(0)
            , m_lastTargetTypeKind(::Windows::UI::Xaml::Interop::TypeKind::Primitive)
        {
        }

        virtual Platform::Object^ Convert(Platform::Object^ value, ::Windows::UI::Xaml::Interop::TypeName targetType, Platform::Object^ parameter, Platform::String^ language)
        {
            m_callCount++;
            m_lastValue = value;
            m_lastTargetTypeName = targetType.Name;
            m_lastTargetTypeKind = targetType.Kind;
            return nullptr;
        }

        virtual Platform::Object^ ConvertBack(Platform::Object^ value, ::Windows::UI::Xaml::Interop::TypeName targetType, Platform::Object^ parameter, Platform::String^ language)
        {
            return value;
        }

        property unsigned int CallCount
        {
            unsigned int get() { return m_callCount; }
        }

        property Platform::Object^ LastValue
        {
            Platform::Object^ get() { return m_lastValue; }
        }

        property Platform::String^ LastTargetTypeName
        {
            Platform::String^ get() { return m_lastTargetTypeName; }
        }

        property ::Windows::UI::Xaml::Interop::TypeKind LastTargetTypeKind
        {
            ::Windows::UI::Xaml::Interop::TypeKind get() { return m_lastTargetTypeKind; }
        }

    private:
        unsigned int m_callCount;
        Platform::Object^ m_lastValue;
        Platform::String^ m_lastTargetTypeName;
        ::Windows::UI::Xaml::Interop::TypeKind m_lastTargetTypeKind;
    };
}

#pragma warning(pop)

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    namespace
    {
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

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

        const wchar_t* SafeData(String^ value)
        {
            return (value == nullptr) ? L"" : value->Data();
        }

        // A Grid whose Loaded EventTrigger animates its own Opacity to 0.5.
        String^ MakeEventTriggerMarkup(const wchar_t* routedEvent)
        {
            std::wstring markup(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' x:Name='TriggerRoot'>"
                L"<Grid.Triggers><EventTrigger RoutedEvent='");
            markup += routedEvent;
            markup +=
                L"'><BeginStoryboard><Storyboard>"
                L"<DoubleAnimation Storyboard.TargetName='TriggerRoot' Storyboard.TargetProperty='Opacity' To='0.5' Duration='0:0:0' />"
                L"</Storyboard></BeginStoryboard></EventTrigger></Grid.Triggers></Grid>";
            return ref new String(markup.c_str());
        }

        bool IsHalf(double value)
        {
            return std::fabs(0.5 - value) < 1e-6;
        }
    }

    bool MetadataTypeNameEdgeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool MetadataTypeNameEdgeIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool MetadataTypeNameEdgeIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void MetadataTypeNameEdgeIntegrationTests::EventTriggerAcceptsLegacyTypePrefix()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        for (bool enforceXbfV2Stream : { true, false })
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");

            Grid^ root = nullptr;
            RunOnUIThread([&]()
            {
                auto loadResult = InvokeAndCapture([&]()
                {
                    root = safe_cast<Grid^>(XamlReader::Load(MakeEventTriggerMarkup(L"!Grid.Loaded")));
                });
                LOG_OUTPUT(L"RoutedEvent='!Grid.Loaded': threw=%d hr=0x%08x message=%s", loadResult.threw ? 1 : 0, loadResult.hr, loadResult.message.c_str());
                VERIFY_IS_FALSE(loadResult.threw, L"The legacy '!' type prefix must be accepted.");
                VERIFY_IS_NOT_NULL(root);
                LOG_OUTPUT(L"Opacity before Loaded: %f", root->Opacity);
                VERIFY_ARE_EQUAL(1.0, root->Opacity);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            // The storyboard starts on Loaded; allow a few frames for the animated value to be applied.
            double opacity = -1.0;
            for (int attempt = 0; attempt < 10; attempt++)
            {
                RunOnUIThread([&]()
                {
                    if (root != nullptr)
                    {
                        opacity = root->Opacity;
                    }
                });
                if (IsHalf(opacity))
                {
                    break;
                }
                TestServices::WindowHelper->WaitForIdle();
            }
            LOG_OUTPUT(L"Opacity after Loaded: %f", opacity);

            RunOnUIThread([&]()
            {
                auto releaseRoot = wil::scope_exit([&]()
                {
                    root = nullptr;
                });

                VERIFY_IS_TRUE(IsHalf(opacity), L"The Loaded trigger's storyboard must run.");

                const wchar_t* const unknownTypeEvents[] = { L"Bogus.Loaded", L"!Bogus.Loaded" };
                for (const wchar_t* routedEvent : unknownTypeEvents)
                {
                    auto result = InvokeAndCapture([&]()
                    {
                        XamlReader::Load(MakeEventTriggerMarkup(routedEvent));
                    });
                    LOG_OUTPUT(L"RoutedEvent='%s': threw=%d hr=0x%08x message=%s", routedEvent, result.threw ? 1 : 0, result.hr, result.message.c_str());
                    VERIFY_IS_TRUE(result.threw, L"An EventTrigger on an unknown type must fail to load.");
                    VERIFY_ARE_EQUAL(c_xamlParseFailed, result.hr);
                    VERIFY_IS_TRUE(result.message.find(L"[Line: 1 Position:") != std::wstring::npos);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    void MetadataTypeNameEdgeIntegrationTests::ConverterTargetTypeForUnresolvedPropertyType()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        struct BindingCase
        {
            const wchar_t* label;
            const wchar_t* propertyName;
            ::Windows::UI::Xaml::Interop::TypeName propertyType;
            bool expectNamedTargetType;
        };

        std::vector<BindingCase> cases;
        std::vector<MetadataTypeNameEdgeTestTypes::TargetTypeRecordingConverter^> converters;
        Grid^ root = nullptr;

        RunOnUIThread([&]()
        {
            ::Windows::UI::Xaml::Interop::TypeName unregisteredCustomType;
            unregisteredCustomType.Name = L"MetadataTypeNameEdge.Unregistered.Widget";
            unregisteredCustomType.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Custom;

            // A framework-looking full name whose short name matches a built-in type in another namespace.
            ::Windows::UI::Xaml::Interop::TypeName mismatchedFrameworkType;
            mismatchedFrameworkType.Name = L"Microsoft.UI.Xaml.Shapes.Button";
            mismatchedFrameworkType.Kind = ::Windows::UI::Xaml::Interop::TypeKind::Metadata;

            cases.push_back({ L"known Object type", L"MetadataTypeNameEdge_ObjectTypedProperty", ::Windows::UI::Xaml::Interop::TypeName(Object::typeid), true });
            cases.push_back({ L"unregistered custom type", L"MetadataTypeNameEdge_UnregisteredTypedProperty", unregisteredCustomType, false });
            cases.push_back({ L"mismatched framework type name", L"MetadataTypeNameEdge_MismatchedFrameworkTypedProperty", mismatchedFrameworkType, false });

            root = ref new Grid();
            for (const auto& bindingCase : cases)
            {
                LOG_OUTPUT(L"Case '%s': property type Name=%s Kind=%d", bindingCase.label, SafeData(bindingCase.propertyType.Name), static_cast<int>(bindingCase.propertyType.Kind));

                // Custom properties are registered on every run: registrations do not survive the per-test shutdown.
                DependencyProperty^ attachedProperty = nullptr;
                auto registerResult = InvokeAndCapture([&]()
                {
                    attachedProperty = DependencyProperty::RegisterAttached(
                        ref new String(bindingCase.propertyName),
                        bindingCase.propertyType,
                        ::Windows::UI::Xaml::Interop::TypeName(Border::typeid),
                        nullptr);
                });
                LOG_OUTPUT(L"  RegisterAttached: threw=%d hr=0x%08x message=%s", registerResult.threw ? 1 : 0, registerResult.hr, registerResult.message.c_str());
                VERIFY_IS_FALSE(registerResult.threw, L"Registering the attached property must succeed.");
                VERIFY_IS_NOT_NULL(attachedProperty);

                auto converter = ref new MetadataTypeNameEdgeTestTypes::TargetTypeRecordingConverter();
                auto binding = ref new Binding();
                binding->Source = ref new String(L"BindingSourceValue");
                binding->Converter = converter;

                auto bindResult = InvokeAndCapture([&]()
                {
                    BindingOperations::SetBinding(root, attachedProperty, binding);
                });
                LOG_OUTPUT(L"  SetBinding: threw=%d hr=0x%08x message=%s", bindResult.threw ? 1 : 0, bindResult.hr, bindResult.message.c_str());
                VERIFY_IS_FALSE(bindResult.threw, L"Binding the attached property must succeed.");

                converters.push_back(converter);
            }

            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto releaseObjects = wil::scope_exit([&]()
            {
                converters.clear();
                root = nullptr;
            });

            VERIFY_ARE_EQUAL(cases.size(), converters.size());
            for (size_t i = 0; i < converters.size(); i++)
            {
                auto converter = converters[i];
                String^ sourceValue = dynamic_cast<String^>(converter->LastValue);
                LOG_OUTPUT(L"Case '%s': Convert calls=%u, value=%s, targetType Name='%s' Kind=%d",
                    cases[i].label,
                    converter->CallCount,
                    SafeData(sourceValue),
                    SafeData(converter->LastTargetTypeName),
                    static_cast<int>(converter->LastTargetTypeKind));

                VERIFY_IS_GREATER_THAN_OR_EQUAL(converter->CallCount, 1u, L"The binding must call its converter.");
                VERIFY_ARE_EQUAL(0, String::CompareOrdinal(L"BindingSourceValue", sourceValue), L"The converter receives the binding source.");
                if (cases[i].expectNamedTargetType)
                {
                    // A known property type is reported as the framework's primitive Object type.
                    VERIFY_ARE_EQUAL(0, String::CompareOrdinal(L"Object", converter->LastTargetTypeName), cases[i].label);
                    VERIFY_ARE_EQUAL(static_cast<int>(::Windows::UI::Xaml::Interop::TypeKind::Primitive), static_cast<int>(converter->LastTargetTypeKind), cases[i].label);
                }
                else
                {
                    // How a property type unknown to the metadata is represented is not specified, but it must never be
                    // reported as a different type: the reported name is either empty or the registered name.
                    const bool hasName = converter->LastTargetTypeName != nullptr && converter->LastTargetTypeName->Length() > 0;
                    const bool isRegisteredName = hasName && String::CompareOrdinal(cases[i].propertyType.Name, converter->LastTargetTypeName) == 0;
                    VERIFY_IS_TRUE(!hasName || isRegisteredName, cases[i].label);
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();
    }

} } } } } }
