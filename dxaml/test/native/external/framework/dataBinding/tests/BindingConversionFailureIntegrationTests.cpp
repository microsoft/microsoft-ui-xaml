// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <CustomPropertySupport.h>
#include <CustomMetadataRegistrar.h>
#include <CustomTypeMetadataProvider.h>
#include <CustomControl.h>
#include <Converter.h>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include "BindingConversionFailureIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Data;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace ::Tests::Native::External::Framework;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

    // Converter that either passes values through or reports "no conversion" (UnsetValue) in both directions,
    // and counts its calls.
    ref class UnsetValueOrPassThroughConverter sealed : public IValueConverter
    {
    public:
        UnsetValueOrPassThroughConverter(bool passThrough)
            : m_passThrough(passThrough)
        {
            ConvertCalls = 0;
            ConvertBackCalls = 0;
        }

        virtual Object^ Convert(Object^ value, ::Windows::UI::Xaml::Interop::TypeName, Object^, String^)
        {
            ConvertCalls = ConvertCalls + 1;
            return m_passThrough ? value : DependencyProperty::UnsetValue;
        }

        virtual Object^ ConvertBack(Object^ value, ::Windows::UI::Xaml::Interop::TypeName, Object^, String^)
        {
            ConvertBackCalls = ConvertBackCalls + 1;
            return m_passThrough ? value : DependencyProperty::UnsetValue;
        }

        property int ConvertCalls;
        property int ConvertBackCalls;

    private:
        bool m_passThrough;
    };

    // Data source whose string property 'Value' can be read but whose setter always fails.
    ref class RejectingSetterDataSource sealed : public Microsoft::UI::Xaml::Tests::Common::CustomPropertyProviderBase
    {
    protected:
        void AddCustomProperties() override
        {
            AddCustomProperty(L"Value", Platform::String::typeid,
                MAKEPROPGET(RejectingSetterDataSource^, Value),
                ref new Microsoft::UI::Xaml::Tests::Common::PropertySetValue([](Platform::Object^ instance, Platform::Object^)
                {
                    auto self = safe_cast<RejectingSetterDataSource^>(instance);
                    self->SetAttempts = self->SetAttempts + 1;
                    throw ref new Platform::FailureException(L"The source rejects every value.");
                }));
        }

    public:
        RejectingSetterDataSource()
        {
            SetAttempts = 0;
        }

        property Platform::String^ Value;
        property int SetAttempts;
    };

    namespace
    {
        const wchar_t c_converterFailedPrefix[] = L"Error: Converter failed to convert value of type";
        const wchar_t c_setterFailedPrefix[] = L"Error: Cannot save value from target back to source.";

        // Runs a UI-thread step and turns an unexpected WinRT exception into a test failure instead of
        // letting it escape the dispatcher callback.
        template <typename TFunction>
        void RunOnUIThreadChecked(const wchar_t* stepName, const TFunction& function)
        {
            RunOnUIThread([&]()
            {
                try
                {
                    function();
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"%s: unexpected exception 0x%08X: %s",
                        stepName,
                        static_cast<unsigned int>(e->HResult),
                        e->Message != nullptr ? e->Message->Data() : L"<no message>");
                    VERIFY_FAIL(L"A product call threw unexpectedly.");
                }
            });
        }

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Run each scenario on both routes; the body drives the UI thread itself.
        template <typename TBody>
        void RunOnBothParserRoutes(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                body();
                TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
            }
        }

        const wchar_t* Str(Platform::String^ value)
        {
            return value == nullptr ? L"" : value->Data();
        }

        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }

            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            if (FAILED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity))) ||
                FAILED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity))))
            {
                return false;
            }

            return firstIdentity.Get() == secondIdentity.Get();
        }

        Binding^ MakeExplicitTwoWayBinding(Platform::Object^ source, Platform::String^ path)
        {
            auto binding = ref new Binding();
            binding->Source = source;
            binding->Path = ref new PropertyPath(path);
            binding->Mode = BindingMode::TwoWay;
            binding->UpdateSourceTrigger = UpdateSourceTrigger::Explicit;
            return binding;
        }

        bool StartsWith(const std::wstring& text, const wchar_t* prefix)
        {
            return text.compare(0, wcslen(prefix), prefix) == 0;
        }

        // True when a single message contains every fragment.
        bool AnyMessageContainsAll(const std::vector<std::wstring>& messages, const std::vector<const wchar_t*>& fragments)
        {
            for (const auto& message : messages)
            {
                bool containsAll = true;
                for (const wchar_t* fragment : fragments)
                {
                    if (message.find(fragment) == std::wstring::npos)
                    {
                        containsAll = false;
                        break;
                    }
                }

                if (containsAll)
                {
                    return true;
                }
            }

            return false;
        }

        // Records DebugSettings.BindingFailed messages for its lifetime. When tracing is forced, the binding
        // engine reports failures even without a debugger attached. Every global setting it changes is
        // restored (on the UI thread) when it goes out of scope.
        class BindingFailedRecorder
        {
        public:
            explicit BindingFailedRecorder(bool forceTracing)
                : m_messages(std::make_shared<std::vector<std::wstring>>())
                , m_forceTracing(forceTracing)
            {
                LOG_OUTPUT(L"Recording BindingFailed (tracing forced: %s)", forceTracing ? L"true" : L"false");
                if (m_forceTracing)
                {
                    TestServices::Utilities->SetForceDebugSettingsTracingEvents(TRUE);
                }

                auto messages = m_messages;
                RunOnUIThread([&]()
                {
                    m_debugSettings = Application::Current->DebugSettings;
                    m_originalIsBindingTracingEnabled = m_debugSettings->IsBindingTracingEnabled;
                    m_debugSettings->IsBindingTracingEnabled = true;
                    m_token = m_debugSettings->BindingFailed += ref new BindingFailedEventHandler(
                        [messages](Platform::Object^, BindingFailedEventArgs^ args)
                        {
                            std::wstring message = Str(args->Message);
                            LOG_OUTPUT(L"BindingFailed: %s", message.c_str());
                            messages->push_back(message);
                        });
                    m_isAttached = true;
                });
            }

            ~BindingFailedRecorder()
            {
                try
                {
                    RunOnUIThread([&]()
                    {
                        if (m_debugSettings != nullptr)
                        {
                            if (m_isAttached)
                            {
                                m_debugSettings->BindingFailed -= m_token;
                            }
                            m_debugSettings->IsBindingTracingEnabled = m_originalIsBindingTracingEnabled;
                            m_debugSettings = nullptr;
                        }

                        if (m_forceTracing)
                        {
                            TestServices::Utilities->SetForceDebugSettingsTracingEvents(FALSE);
                        }
                    });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to restore the binding tracing settings.");
                }
            }

            void Clear()
            {
                auto messages = m_messages;
                RunOnUIThread([messages]()
                {
                    messages->clear();
                });
            }

            std::vector<std::wstring> Snapshot()
            {
                std::vector<std::wstring> copy;
                auto messages = m_messages;
                RunOnUIThread([&copy, messages]()
                {
                    copy = *messages;
                });
                return copy;
            }

            BindingFailedRecorder(const BindingFailedRecorder&) = delete;
            BindingFailedRecorder& operator=(const BindingFailedRecorder&) = delete;

        private:
            std::shared_ptr<std::vector<std::wstring>> m_messages;
            bool m_forceTracing = false;
            DebugSettings^ m_debugSettings = nullptr;
            bool m_originalIsBindingTracingEnabled = false;
            bool m_isAttached = false;
            ::Windows::Foundation::EventRegistrationToken m_token;
        };
    }

    bool BindingConversionFailureIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool BindingConversionFailureIntegrationTests::TestSetup()
    {
        // The custom-typed dependency properties of CustomControl are registered for every test and cleared
        // when XAML shuts down.
        TestServices::WindowHelper->InitializeXaml(ref new MetadataProvider(), ref new CustomMetadataRegistrar<CustomControl>());
        return true;
    }

    bool BindingConversionFailureIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void BindingConversionFailureIntegrationTests::ConverterReturningUnsetValueUsesFallbackAndSkipsSourceUpdate()
    {
        TestCleanupWrapper cleanup;

        struct ConverterCase
        {
            const wchar_t* name;
            bool passThrough;
            const wchar_t* fallbackValue;
            const wchar_t* expectedInitialTarget;
            const wchar_t* expectedSourceAfterUpdate;
        };

        const ConverterCase cases[] =
        {
            { L"UnsetValue with FallbackValue", false, L"fb", L"fb", L"source" },
            { L"UnsetValue without FallbackValue", false, nullptr, L"", L"source" },
            { L"pass-through (control)", true, L"fb", L"source", L"new" },
        };

        for (const ConverterCase& converterCase : cases)
        {
            RunOnUIThreadChecked(converterCase.name, [&]()
            {
                LOG_OUTPUT(L"Case: %s", converterCase.name);
                auto source = ref new TextBlock();
                source->Text = L"source";

                auto converter = ref new UnsetValueOrPassThroughConverter(converterCase.passThrough);
                auto binding = MakeExplicitTwoWayBinding(source, L"Text");
                binding->Converter = converter;
                if (converterCase.fallbackValue != nullptr)
                {
                    binding->FallbackValue = ref new String(converterCase.fallbackValue);
                }

                auto target = ref new TextBox();
                target->SetBinding(TextBox::TextProperty, binding);
                LOG_OUTPUT(L"  initial target text '%s' (Convert calls: %d)", Str(target->Text), converter->ConvertCalls);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(converter->ConvertCalls, 1);
                VERIFY_ARE_EQUAL(ref new String(converterCase.expectedInitialTarget), target->Text);
                VERIFY_ARE_EQUAL(0, converter->ConvertBackCalls);

                target->Text = L"new";
                target->GetBindingExpression(TextBox::TextProperty)->UpdateSource();

                LOG_OUTPUT(L"  after UpdateSource: source '%s', target '%s' (ConvertBack calls: %d)",
                    Str(source->Text), Str(target->Text), converter->ConvertBackCalls);
                VERIFY_ARE_EQUAL(1, converter->ConvertBackCalls, L"UpdateSource must consult the converter.");
                VERIFY_ARE_EQUAL(ref new String(converterCase.expectedSourceAfterUpdate), source->Text);
                VERIFY_ARE_EQUAL(ref new String(L"new"), target->Text);
            });
        }
    }

    void BindingConversionFailureIntegrationTests::UnconvertibleFallbackValueUsesPropertyDefault()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            Border^ target = nullptr;

            RunOnUIThreadChecked(L"Load the fallback scene", [&]()
            {
                auto root = safe_cast<StackPanel^>(XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' DataContext='ctx'>"
                    L"  <Border"
                    L"    Width='{Binding Missing, FallbackValue=abc}'"
                    L"    MinWidth='{Binding Missing, FallbackValue=abc}'"
                    L"    MaxWidth='{Binding Missing, FallbackValue=abc}'"
                    L"    Height='{Binding Missing, FallbackValue=12}' />"
                    L"</StackPanel>"));
                target = safe_cast<Border^>(root->Children->GetAt(0));
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThreadChecked(L"Verify the fallback results", [&]()
            {
                LOG_OUTPUT(L"Width=%f MinWidth=%f MaxWidth=%f Height=%f", target->Width, target->MinWidth, target->MaxWidth, target->Height);
                VERIFY_IS_NOT_NULL(target->GetBindingExpression(FrameworkElement::WidthProperty), L"The binding stays attached.");
                VERIFY_IS_TRUE(std::isnan(target->Width), L"Width default is NaN.");
                VERIFY_ARE_EQUAL(0.0, target->MinWidth);
                VERIFY_IS_TRUE(std::isinf(target->MaxWidth) && target->MaxWidth > 0, L"MaxWidth default is +Infinity.");
                VERIFY_ARE_EQUAL(12.0, target->Height, L"A convertible FallbackValue is applied.");
            });

            RunOnUIThread([&]()
            {
                target = nullptr;
            });
        });
    }

    void BindingConversionFailureIntegrationTests::FailingSourceSetterIsSwallowedAndReportedThroughBindingFailed()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RejectingSetterDataSource^ source = nullptr;
        TextBox^ target = nullptr;

        RunOnUIThreadChecked(L"Bind to the rejecting source", [&]()
        {
            source = ref new RejectingSetterDataSource();
            source->Value = L"original";
            target = ref new TextBox();
            target->SetBinding(TextBox::TextProperty, MakeExplicitTwoWayBinding(source, L"Value"));
            VERIFY_ARE_EQUAL(ref new String(L"original"), target->Text);
        });

        struct SetterPass
        {
            bool forceTracing;
            const wchar_t* newText;
            int expectedSetAttempts;
        };
        const SetterPass passes[] = { { false, L"first", 1 }, { true, L"second", 2 } };

        for (const SetterPass& pass : passes)
        {
            BindingFailedRecorder recorder(pass.forceTracing);

            RunOnUIThreadChecked(L"UpdateSource into a failing setter", [&]()
            {
                target->Text = ref new String(pass.newText);
                target->GetBindingExpression(TextBox::TextProperty)->UpdateSource();

                LOG_OUTPUT(L"After UpdateSource: setter attempts %d, source '%s', target '%s'",
                    source->SetAttempts, Str(source->Value), Str(target->Text));
                VERIFY_ARE_EQUAL(pass.expectedSetAttempts, source->SetAttempts, L"UpdateSource must reach the source setter.");
                VERIFY_ARE_EQUAL(ref new String(L"original"), source->Value);
                VERIFY_ARE_EQUAL(ref new String(pass.newText), target->Text);
                VERIFY_IS_NOT_NULL(target->GetBindingExpression(TextBox::TextProperty), L"The binding stays attached.");
            });
            TestServices::WindowHelper->WaitForIdle();

            auto messages = recorder.Snapshot();
            LOG_OUTPUT(L"BindingFailed messages: %u", static_cast<unsigned int>(messages.size()));
            if (!pass.forceTracing)
            {
                // Binding failure logging is also turned on when a debugger is attached, so the absence of the event is
                // only a contract without a debugger.
                if (!IsDebuggerPresent())
                {
                    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(messages.size()), L"Without tracing no BindingFailed is raised.");
                }
            }
            else
            {
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(messages.size()));
                VERIFY_IS_TRUE(StartsWith(messages[0], c_setterFailedPrefix));
                VERIFY_IS_TRUE(messages[0].find(L"Path='Value'") != std::wstring::npos);
                VERIFY_IS_TRUE(messages[0].find(L"target property is 'Text'") != std::wstring::npos);
            }
        }

        RunOnUIThread([&]()
        {
            source = nullptr;
            target = nullptr;
        });
    }

    void BindingConversionFailureIntegrationTests::BuiltInValueForCustomTypedPropertyFallsBack()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        BindingFailedRecorder recorder(true);

        enum class SourceKind { BoxedString, TextBlockElement };
        struct SourceCase
        {
            const wchar_t* name;
            SourceKind kind;
        };
        const SourceCase cases[] =
        {
            { L"boxed string", SourceKind::BoxedString },
            { L"TextBlock", SourceKind::TextBlockElement },
        };

        for (const SourceCase& sourceCase : cases)
        {
            recorder.Clear();

            RunOnUIThreadChecked(sourceCase.name, [&]()
            {
                LOG_OUTPUT(L"Source: %s", sourceCase.name);
                Platform::Object^ sourceValue = nullptr;
                switch (sourceCase.kind)
                {
                case SourceKind::BoxedString:
                    sourceValue = ref new String(L"text");
                    break;
                case SourceKind::TextBlockElement:
                    sourceValue = ref new TextBlock();
                    break;
                }

                auto binding = ref new Binding();
                binding->Source = sourceValue;
                auto target = ref new CustomControl();
                target->SetBinding(CustomControl::VectorProperty, binding);

                auto value = target->GetValue(CustomControl::VectorProperty);
                LOG_OUTPUT(L"  Vector value is %s", value == nullptr ? L"null" : (AreSameObject(sourceValue, value) ? L"the source object" : L"another object"));
                VERIFY_IS_NULL(value, L"An incompatible built-in value is not transferred; the property keeps its default.");
            });
            TestServices::WindowHelper->WaitForIdle();

            auto messages = recorder.Snapshot();
            LOG_OUTPUT(L"  BindingFailed messages: %u", static_cast<unsigned int>(messages.size()));
            // Exactly one conversion failure naming the custom target property type is reported for the binding.
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(messages.size()));
            VERIFY_IS_TRUE(AnyMessageContainsAll(messages, { c_converterFailedPrefix, L"to type 'IVector`1<Tests.Native.External.Framework.CustomControl>'" }));
        }
    }

    void BindingConversionFailureIntegrationTests::TwoWayUpdateIntoCustomTypedSourceRejectsBuiltInValue()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        BindingFailedRecorder recorder(true);

        CustomControl^ source = nullptr;
        TextBox^ target = nullptr;

        RunOnUIThreadChecked(L"Bind TextBox.Text to CustomControl.Vector", [&]()
        {
            source = ref new CustomControl();
            target = ref new TextBox();
            target->SetBinding(TextBox::TextProperty, MakeExplicitTwoWayBinding(source, L"Vector"));

            auto expression = target->GetBindingExpression(TextBox::TextProperty);
            VERIFY_IS_NOT_NULL(expression);
            LOG_OUTPUT(L"DataItem is the source: %s; initial target text '%s'",
                AreSameObject(source, expression->DataItem) ? L"true" : L"false", Str(target->Text));
            VERIFY_IS_TRUE(AreSameObject(source, expression->DataItem));
        });
        recorder.Clear();

        RunOnUIThreadChecked(L"UpdateSource with a string", [&]()
        {
            target->Text = L"abc";
            target->GetBindingExpression(TextBox::TextProperty)->UpdateSource();

            auto sourceValue = source->GetValue(CustomControl::VectorProperty);
            LOG_OUTPUT(L"After UpdateSource: source Vector is %s, target '%s'", sourceValue == nullptr ? L"null" : L"not null", Str(target->Text));
            VERIFY_IS_NULL(sourceValue, L"A string cannot be stored in the custom-typed source property.");
            VERIFY_ARE_EQUAL(ref new String(L"abc"), target->Text);
        });
        TestServices::WindowHelper->WaitForIdle();

        auto messages = recorder.Snapshot();
        LOG_OUTPUT(L"BindingFailed messages: %u", static_cast<unsigned int>(messages.size()));
        VERIFY_IS_TRUE(AnyMessageContainsAll(messages, { c_converterFailedPrefix, L"Path='Vector'" }));

        // A custom-typed value that is not an instance of the source property type cannot be validated by the
        // binding engine; writing it back must not throw.
        recorder.Clear();
        RunOnUIThreadChecked(L"UpdateSource with a custom-typed value", [&]()
        {
            auto customSource = ref new CustomControl();
            auto customTarget = ref new CustomControl();
            customTarget->SetBinding(CustomControl::WorkingTagProperty, MakeExplicitTwoWayBinding(customSource, L"Vector"));

            auto writtenValue = ref new CustomControl();
            customTarget->WorkingTag = writtenValue;
            customTarget->GetBindingExpression(CustomControl::WorkingTagProperty)->UpdateSource();

            auto storedValue = customSource->GetValue(CustomControl::VectorProperty);
            LOG_OUTPUT(L"Source Vector after the custom write-back is %s",
                storedValue == nullptr ? L"null" : (AreSameObject(writtenValue, storedValue) ? L"the written value" : L"another object"));
            // No-throw check: reaching this point means UpdateSource handled the unvalidated custom value without
            // throwing; what the source property stores for it is intentionally not asserted.
        });
        TestServices::WindowHelper->WaitForIdle();

        auto customMessages = recorder.Snapshot();
        LOG_OUTPUT(L"BindingFailed messages for the custom write-back: %u", static_cast<unsigned int>(customMessages.size()));

        RunOnUIThread([&]()
        {
            source = nullptr;
            target = nullptr;
        });
    }

    void BindingConversionFailureIntegrationTests::BindingFailedTraceReportsTargetNameAndNullValues()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        BindingFailedRecorder recorder(true);

        enum class ExpectedTarget { NullFill, NaNWidth };
        struct TraceScene
        {
            const wchar_t* name;
            const wchar_t* targetMarkup;
            ExpectedTarget expectedTarget;
            std::vector<const wchar_t*> expectedFragments;
        };

        const TraceScene scenes[] =
        {
            {
                L"named target",
                L"  <Rectangle x:Name='namedTarget' Height='50' Width='50' Fill='{Binding Width,ElementName=m_switch,Mode=OneWay,Converter={StaticResource IdentityConverter}}' />",
                ExpectedTarget::NullFill,
                { c_converterFailedPrefix, L"Path='Width'", L"(Name='namedTarget')", L"target property is 'Fill'" }
            },
            {
                L"null converted value",
                L"  <Rectangle Height='50' Width='{Binding Tag,ElementName=m_switch,Mode=OneWay,Converter={StaticResource NullConverter},TargetNullValue=5}' />",
                ExpectedTarget::NaNWidth,
                { c_converterFailedPrefix, L"value of type 'null'", L"Path='Tag'", L"target property is 'Width'" }
            },
        };

        for (const TraceScene& scene : scenes)
        {
            RunOnBothParserRoutes([&]()
            {
                LOG_OUTPUT(L"Scene: %s", scene.name);
                recorder.Clear();
                xaml_shapes::Rectangle^ target = nullptr;

                RunOnUIThreadChecked(scene.name, [&]()
                {
                    std::wstring markup =
                        L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                        L"   xmlns:local='using:Tests.Native.External.Framework'>"
                        L"  <StackPanel.Resources>"
                        L"    <local:IdentityConverter x:Key='IdentityConverter' />"
                        L"    <local:NullConverter x:Key='NullConverter' />"
                        L"  </StackPanel.Resources>"
                        L"  <ToggleSwitch x:Name='m_switch' Width='100' />";
                    markup += scene.targetMarkup;
                    markup += L"</StackPanel>";

                    auto root = safe_cast<StackPanel^>(XamlReader::Load(ref new String(markup.c_str())));
                    target = safe_cast<xaml_shapes::Rectangle^>(root->Children->GetAt(1));
                    TestServices::WindowHelper->WindowContent = root;
                });
                TestServices::WindowHelper->WaitForIdle();

                RunOnUIThreadChecked(L"Verify the target value", [&]()
                {
                    if (scene.expectedTarget == ExpectedTarget::NullFill)
                    {
                        LOG_OUTPUT(L"Fill is %s", target->Fill == nullptr ? L"null" : L"not null");
                        VERIFY_IS_NULL(target->Fill, L"Fill falls back to its default.");
                    }
                    else
                    {
                        LOG_OUTPUT(L"Width=%f", target->Width);
                        VERIFY_IS_TRUE(std::isnan(target->Width), L"Width falls back to its default.");
                    }
                });

                RunOnUIThread([&]()
                {
                    target = nullptr;
                });

                auto messages = recorder.Snapshot();
                LOG_OUTPUT(L"BindingFailed messages: %u", static_cast<unsigned int>(messages.size()));
                VERIFY_IS_TRUE(AnyMessageContainsAll(messages, scene.expectedFragments));
            });
        }
    }

    void BindingConversionFailureIntegrationTests::ThemeChangeLosingFallbackThemeResourceKeepsValue()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            Grid^ root = nullptr;
            Microsoft::UI::Xaml::Shapes::Rectangle^ rectangle = nullptr;
            Microsoft::UI::Xaml::Shapes::Rectangle^ control = nullptr;
            RunOnUIThreadChecked(L"Load", [&]()
            {
                // The binding has no source, so it shows its FallbackValue, a theme resource defined for both themes.
                root = safe_cast<Grid^>(XamlReader::Load(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' RequestedTheme='Light'>"
                    L"<Grid.Resources><ResourceDictionary><ResourceDictionary.ThemeDictionaries>"
                    L"<ResourceDictionary x:Key='Light'><SolidColorBrush x:Key='FallbackBrush' Color='Red'/><SolidColorBrush x:Key='ControlBrush' Color='Red'/></ResourceDictionary>"
                    L"<ResourceDictionary x:Key='Dark'><SolidColorBrush x:Key='FallbackBrush' Color='Blue'/><SolidColorBrush x:Key='ControlBrush' Color='Blue'/></ResourceDictionary>"
                    L"</ResourceDictionary.ThemeDictionaries></ResourceDictionary></Grid.Resources>"
                    L"<StackPanel>"
                    L"<Rectangle x:Name='rectangle' Width='10' Height='10' Fill='{Binding NoSuchPath, FallbackValue={ThemeResource FallbackBrush}}'/>"
                    L"<Rectangle x:Name='control' Width='10' Height='10' Fill='{Binding NoSuchPath, FallbackValue={ThemeResource ControlBrush}}'/>"
                    L"</StackPanel></Grid>"));
                rectangle = safe_cast<Microsoft::UI::Xaml::Shapes::Rectangle^>(root->FindName(L"rectangle"));
                control = safe_cast<Microsoft::UI::Xaml::Shapes::Rectangle^>(root->FindName(L"control"));
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThreadChecked(L"Remove the Dark resource and switch to Dark", [&]()
            {
                auto before = dynamic_cast<SolidColorBrush^>(rectangle->Fill);
                VERIFY_IS_NOT_NULL(before, L"The fallback brush is shown.");
                VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Red, before->Color, L"The Light fallback brush is shown.");

                auto dark = safe_cast<ResourceDictionary^>(root->Resources->ThemeDictionaries->Lookup(StringReference(L"Dark")));
                dark->Remove(StringReference(L"FallbackBrush"));
                VERIFY_IS_FALSE(dark->HasKey(StringReference(L"FallbackBrush")));

                root->RequestedTheme = ElementTheme::Dark;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThreadChecked(L"Read after the theme change", [&]()
            {
                auto release = wil::scope_exit([&]()
                {
                    rectangle = nullptr;
                    control = nullptr;
                    root = nullptr;
                });

                VERIFY_ARE_EQUAL(ElementTheme::Dark, root->ActualTheme, L"The theme change happened.");
                auto controlBrush = dynamic_cast<SolidColorBrush^>(control->Fill);
                VERIFY_IS_NOT_NULL(controlBrush);
                VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Blue, controlBrush->Color, L"Positive control: a FallbackValue theme resource that exists in Dark follows the theme change.");
                auto after = dynamic_cast<SolidColorBrush^>(rectangle->Fill);
                VERIFY_IS_NOT_NULL(after, L"The binding still shows a brush.");
                LOG_OUTPUT(L"Fill after the theme change: A=%u R=%u G=%u B=%u", after->Color.A, after->Color.R, after->Color.G, after->Color.B);
                VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Red, after->Color, L"Without a Dark resource the last resolved fallback value is kept.");
            });
        });
    }
} } } } } }
