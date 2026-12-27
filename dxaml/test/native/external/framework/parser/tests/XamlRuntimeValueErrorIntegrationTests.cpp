// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <CustomTypeMetadataProvider.h>
#include <MarkupExtensionTests.CustomMarkupExtension.h>
#include <string>
#include "XamlRuntimeValueErrorIntegrationTests.h"

using namespace Platform;
using namespace ::Windows::UI::Xaml::Interop;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        namespace customExtensions = ::Tests::Native::External::Framework::MarkupExtensions;

        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        // Test infrastructure enables EnforceXbfV2Stream for every test (text XAML is converted to an XBFv2
        // stream before loading), while the product default is disabled (text is written directly by the
        // ObjectWriter). Run each scenario on both routes.
        template <typename TBody>
        void RunOnBothParserRoutes(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                RunOnUIThread(body);
            }
        }

        struct LoadOutcome
        {
            Object^ root = nullptr;
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
        };

        LoadOutcome TryLoad(const std::wstring& markup)
        {
            LOG_OUTPUT(L"Loading %s", markup.c_str());
            LoadOutcome outcome;
            try
            {
                outcome.root = XamlReader::Load(ref new String(markup.c_str()));
            }
            catch (Exception^ e)
            {
                outcome.threw = true;
                outcome.hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    outcome.message = e->Message->Data();
                }
            }

            if (outcome.threw)
            {
                LOG_OUTPUT(L"  Load failed: 0x%08X %s", static_cast<unsigned int>(outcome.hr), outcome.message.c_str());
            }
            else
            {
                LOG_OUTPUT(L"  Load succeeded");
            }
            return outcome;
        }

        // Loads markup that must be rejected; verifies the parse HRESULT and the reported location. Returns the message.
        std::wstring VerifyLoadFails(const std::wstring& markup, const wchar_t* expectedLocation)
        {
            auto outcome = TryLoad(markup);
            VERIFY_IS_TRUE(outcome.threw, L"Invalid markup must not load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.hr);
            VERIFY_IS_TRUE(outcome.message.find(expectedLocation) != std::wstring::npos, expectedLocation);
            return outcome.message;
        }

        template <typename T>
        T^ LoadAs(const std::wstring& markup)
        {
            auto outcome = TryLoad(markup);
            VERIFY_IS_FALSE(outcome.threw, L"Valid markup must load.");
            auto root = dynamic_cast<T^>(outcome.root);
            VERIFY_IS_NOT_NULL(root, L"The load must return a root of the expected type.");
            return root;
        }

        bool AreSameObject(Object^ first, Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return (first == nullptr) && (second == nullptr);
            }

            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }

        struct ThemeDictionariesSnapshot
        {
            bool threw = false;
            HRESULT hr = S_OK;
            std::wstring message;
            unsigned int size = 0;
            bool hasLight = false;
            bool hasDark = false;
        };

        // Reads ThemeDictionaries; theme dictionary content may be created on first access, so failures are captured.
        ThemeDictionariesSnapshot ReadThemeDictionaries(ResourceDictionary^ dictionary)
        {
            ThemeDictionariesSnapshot snapshot;
            try
            {
                auto themes = dictionary->ThemeDictionaries;
                snapshot.size = themes->Size;
                snapshot.hasLight = themes->HasKey(StringReference(L"Light"));
                snapshot.hasDark = themes->HasKey(StringReference(L"Dark"));
            }
            catch (Exception^ e)
            {
                snapshot.threw = true;
                snapshot.hr = static_cast<HRESULT>(e->HResult);
                if (e->Message != nullptr)
                {
                    snapshot.message = e->Message->Data();
                }
            }

            LOG_OUTPUT(L"  ThemeDictionaries: threw=%d hr=0x%08X size=%u Light=%d Dark=%d %s",
                snapshot.threw ? 1 : 0,
                static_cast<unsigned int>(snapshot.hr),
                snapshot.size,
                snapshot.hasLight ? 1 : 0,
                snapshot.hasDark ? 1 : 0,
                snapshot.message.c_str());
            return snapshot;
        }
    }

    bool XamlRuntimeValueErrorIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlRuntimeValueErrorIntegrationTests::TestSetup()
    {
        // The custom markup extension types of this test DLL are resolved through its metadata provider.
        TestServices::WindowHelper->InitializeXaml(ref new MetadataProvider());
        return true;
    }

    bool XamlRuntimeValueErrorIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlRuntimeValueErrorIntegrationTests::PropertyAssignmentRulesAreEnforcedOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        bool isFirstRejectedLoad = true;
        RunOnBothParserRoutes([&]()
        {
            // A writable Double property accepts a value; the read-only ActualWidth does not. The attribute starts on
            // line 2, column 5.
            auto widthBorder = LoadAs<Border>(L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='5' />");
            VERIFY_ARE_EQUAL(5.0, widthBorder->Width);
            const std::wstring readOnlyMessage = VerifyLoadFails(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'\n    ActualWidth='5' />",
                L"[Line: 2 Position: 5]");

            // The diagnosis names the read-only property by its full name. Only the first rejected load of the test is
            // checked: once a session has reported an error, a later description can repeat an earlier error's text.
            if (isFirstRejectedLoad)
            {
                isFirstRejectedLoad = false;
                VERIFY_IS_TRUE(readOnlyMessage.find(L"'Microsoft.UI.Xaml.FrameworkElement.ActualWidth'") != std::wstring::npos,
                    L"The read-only diagnosis must name the property by its full name.");
            }

            // A Double property accepts a Double object element but not a brush object; the error is reported at the
            // brush element's name (line 1, column 90).
            auto doubleBorder = LoadAs<Border>(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<Border.Width><x:Double>5</x:Double></Border.Width></Border>");
            VERIFY_ARE_EQUAL(5.0, doubleBorder->Width);
            VerifyLoadFails(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border.Width><SolidColorBrush/></Border.Width></Border>",
                L"[Line: 1 Position: 90]");
        });
    }

    void XamlRuntimeValueErrorIntegrationTests::InitialTemplateValidationKeepsTemplateBindingsUsable()
    {
        TestCleanupWrapper cleanup;

        // Validating the template content while loading (an expansion without a templated parent) must leave its
        // TemplateBindings usable. This runs on the product's default text parser route.
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, false);

            Button^ button = nullptr;
            SolidColorBrush^ brush = nullptr;
            Border^ templateRoot = nullptr;

            RunOnUIThread([&]()
            {
                ControlTemplate^ controlTemplate = nullptr;
                try
                {
                    controlTemplate = dynamic_cast<ControlTemplate^>(XamlReader::LoadWithInitialTemplateValidation(
                        L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='Button'>"
                        L"<Border Opacity='{TemplateBinding Opacity}' Background='{TemplateBinding Background}'/>"
                        L"</ControlTemplate>"));
                }
                catch (Exception^ e)
                {
                    LOG_OUTPUT(L"Unexpected load failure 0x%08X: %s", static_cast<unsigned int>(e->HResult), e->Message ? e->Message->Data() : L"");
                }

                VERIFY_IS_NOT_NULL(controlTemplate, L"A template with TemplateBindings on dependency properties must pass validation and load.");
                VERIFY_ARE_EQUAL(TypeName(Button::typeid).Name, controlTemplate->TargetType.Name);

                brush = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
                button = ref new Button();
                button->Opacity = 0.25;
                button->Background = brush;
                button->Template = controlTemplate;

                auto host = ref new Grid();
                host->Children->Append(button);
                TestServices::WindowHelper->WindowContent = host;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_NOT_NULL(button);
                VERIFY_ARE_EQUAL(1, VisualTreeHelper::GetChildrenCount(button), L"The template must have been applied.");
                templateRoot = dynamic_cast<Border^>(VisualTreeHelper::GetChild(button, 0));
                VERIFY_IS_NOT_NULL(templateRoot, L"The template root must be the Border.");
                VERIFY_ARE_EQUAL(0.25, templateRoot->Opacity);
                VERIFY_IS_TRUE(AreSameObject(brush, templateRoot->Background), L"The template root must use the Button's Background brush.");

                button->Opacity = 0.5;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_NOT_NULL(templateRoot);
                VERIFY_ARE_EQUAL(0.5, templateRoot->Opacity, L"The TemplateBinding must follow the templated parent's later change.");
            });

            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = nullptr;
                templateRoot = nullptr;
                button = nullptr;
                brush = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    void XamlRuntimeValueErrorIntegrationTests::ThrowingCustomMarkupExtensionFailsLoadOnBothRoutes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // The extension's attribute starts on line 2, column 11.
        const std::wstring markup(
            L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
            L" xmlns:local='using:Tests.Native.External.Framework.MarkupExtensions'>\n"
            L"  <Button Tag='{local:InvokeStaticCallback}' /></StackPanel>");

        RunOnBothParserRoutes([&]()
        {
            int invocations = 0;
            auto resetCallback = wil::scope_exit([]()
            {
                customExtensions::InvokeStaticCallbackExtension::SetStaticCallback(nullptr);
            });

            // Control: the same extension loads when ProvideValue succeeds.
            customExtensions::InvokeStaticCallbackExtension::SetStaticCallback([&invocations](IXamlServiceProvider^)
            {
                invocations++;
            });
            auto panel = LoadAs<StackPanel>(markup);
            VERIFY_ARE_EQUAL(1, invocations, L"ProvideValue must be called once.");
            VERIFY_ARE_EQUAL(1u, panel->Children->Size);
            VERIFY_IS_NOT_NULL(dynamic_cast<Button^>(panel->Children->GetAt(0)));

            invocations = 0;
            customExtensions::InvokeStaticCallbackExtension::SetStaticCallback([&invocations](IXamlServiceProvider^)
            {
                invocations++;
                throw ref new InvalidArgumentException();
            });
            auto outcome = TryLoad(markup);
            LOG_OUTPUT(L"  invocations=%d threw=%d hr=0x%08X", invocations, outcome.threw ? 1 : 0, static_cast<unsigned int>(outcome.hr));
            VERIFY_ARE_EQUAL(1, invocations, L"ProvideValue must be called once.");
            VERIFY_IS_TRUE(outcome.threw, L"A markup extension that cannot provide a value must fail the load.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, outcome.hr);
            VERIFY_IS_TRUE(outcome.message.find(L"[Line: 2 Position: 11]") != std::wstring::npos, L"[Line: 2 Position: 11]");
        });
    }

    void XamlRuntimeValueErrorIntegrationTests::ThemeDictionaryItemsRequireUniqueKeys()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnBothParserRoutes([&]()
        {
            // Control: one Light and one Dark dictionary.
            {
                auto dictionary = LoadAs<ResourceDictionary>(
                    L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<ResourceDictionary.ThemeDictionaries>"
                    L"<ResourceDictionary x:Key='Light'><SolidColorBrush x:Key='B' Color='Red'/></ResourceDictionary>"
                    L"<ResourceDictionary x:Key='Dark'><SolidColorBrush x:Key='B' Color='Blue'/></ResourceDictionary>"
                    L"</ResourceDictionary.ThemeDictionaries></ResourceDictionary>");
                auto snapshot = ReadThemeDictionaries(dictionary);
                VERIFY_IS_FALSE(snapshot.threw);
                VERIFY_ARE_EQUAL(2u, snapshot.size);
                VERIFY_IS_TRUE(snapshot.hasLight);
                VERIFY_IS_TRUE(snapshot.hasDark);

                try
                {
                    auto light = dynamic_cast<ResourceDictionary^>(dictionary->ThemeDictionaries->Lookup(StringReference(L"Light")));
                    VERIFY_IS_NOT_NULL(light);
                    auto lightBrush = dynamic_cast<SolidColorBrush^>(light->Lookup(StringReference(L"B")));
                    VERIFY_IS_NOT_NULL(lightBrush);
                    VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Red, lightBrush->Color);

                    auto dark = dynamic_cast<ResourceDictionary^>(dictionary->ThemeDictionaries->Lookup(StringReference(L"Dark")));
                    VERIFY_IS_NOT_NULL(dark);
                    auto darkBrush = dynamic_cast<SolidColorBrush^>(dark->Lookup(StringReference(L"B")));
                    VERIFY_IS_NOT_NULL(darkBrush);
                    VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Blue, darkBrush->Color);
                }
                catch (Exception^ e)
                {
                    LOG_OUTPUT(L"Unexpected failure 0x%08X: %s", static_cast<unsigned int>(e->HResult), e->Message ? e->Message->Data() : L"");
                    VERIFY_FAIL(L"Reading the theme dictionaries must succeed.");
                }
            }

            // The same theme key twice is rejected while the markup is loaded.
            auto duplicate = TryLoad(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<ResourceDictionary.ThemeDictionaries>"
                L"<ResourceDictionary x:Key='Light'><SolidColorBrush x:Key='B' Color='Red'/></ResourceDictionary>"
                L"<ResourceDictionary x:Key='Light'><SolidColorBrush x:Key='B' Color='Blue'/></ResourceDictionary>"
                L"</ResourceDictionary.ThemeDictionaries></ResourceDictionary>");
            VERIFY_IS_TRUE(duplicate.threw, L"Theme dictionary keys must be unique.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, duplicate.hr);
            // The duplicate is reported at the first attribute of the duplicate dictionary's first item (line 1, column 336)
            // and names the repeated key.
            VERIFY_IS_TRUE(duplicate.message.find(L"[Line: 1 Position: 336]") != std::wstring::npos, L"[Line: 1 Position: 336]");
            VERIFY_IS_TRUE(duplicate.message.find(L"'Light'") != std::wstring::npos, L"The duplicate-key diagnosis must name the repeated key.");
        });

        // An unkeyed item in ThemeDictionaries is rejected by the text parser; the error is reported at the item's
        // first attribute (Color, line 1, column 197).
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, false);
            RunOnUIThread([&]()
            {
                auto unkeyed = TryLoad(
                    L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<ResourceDictionary.ThemeDictionaries><SolidColorBrush Color='Red'/></ResourceDictionary.ThemeDictionaries>"
                    L"</ResourceDictionary>");
                VERIFY_IS_TRUE(unkeyed.threw, L"Items added to ThemeDictionaries need a key.");
                VERIFY_ARE_EQUAL(c_xamlParseFailed, unkeyed.hr);
                VERIFY_IS_TRUE(unkeyed.message.find(L"[Line: 1 Position: 197]") != std::wstring::npos, L"The error is reported at the first attribute of the unkeyed SolidColorBrush.");
            });
        }
    }

    void XamlRuntimeValueErrorIntegrationTests::ImplicitStyleIsKeyedByTypeAndNullKeyIsRejected()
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
                // A Style without x:Key is stored under its TargetType: the dictionary finds it by the type, not by the
                // type's name used as a string key.
                root = LoadAs<Grid>(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<Grid.Resources><Style TargetType='Button'><Setter Property='Width' Value='42'/></Style></Grid.Resources>"
                    L"<Button x:Name='styledButton' Content='Styled'/></Grid>");
                auto resources = root->Resources;
                VERIFY_ARE_EQUAL(1u, resources->Size);
                auto typeKey = ref new Box<TypeName>(Button::typeid);
                VERIFY_IS_TRUE(resources->HasKey(typeKey), L"The implicit Style must be keyed by its TargetType.");
                auto style = dynamic_cast<Style^>(resources->Lookup(typeKey));
                VERIFY_IS_NOT_NULL(style);
                VERIFY_ARE_EQUAL(0, String::CompareOrdinal(TypeName(Button::typeid).Name, style->TargetType.Name));
                VERIFY_IS_FALSE(resources->HasKey(StringReference(L"Microsoft.UI.Xaml.Controls.Button")), L"The type's full name is not a string key.");
                VERIFY_IS_FALSE(resources->HasKey(StringReference(L"Button")), L"The type's short name is not a string key.");

                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto releaseRoot = wil::scope_exit([&]()
                {
                    TestServices::WindowHelper->WindowContent = nullptr;
                    root = nullptr;
                });

                VERIFY_IS_NOT_NULL(root);
                auto button = dynamic_cast<Button^>(root->FindName(L"styledButton"));
                VERIFY_IS_NOT_NULL(button);
                VERIFY_ARE_EQUAL(42.0, button->Width, L"The implicit Style must be applied to a Button in its scope.");
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // On the text parser route a dictionary item whose key is null is rejected; the error is reported on the item's
        // line at its Color attribute (line 2, column 37).
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, false);
            RunOnUIThread([&]()
            {
                VerifyLoadFails(
                    L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>\n"
                    L"  <SolidColorBrush x:Key='{x:Null}' Color='Red'/></ResourceDictionary>",
                    L"[Line: 2 Position: 37]");
            });
        }
    }
} } } } } }
