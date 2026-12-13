// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <cmath>
#include <string>
#include "ThemeResourceTextRouteIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace MarkupExtensions {

    namespace
    {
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

        void VerifyParseFailure(const CallResult& result, const wchar_t* expectedLocation)
        {
            LOG_OUTPUT(L"threw=%d hr=0x%08x message=%s", result.threw ? 1 : 0, result.hr, result.message.c_str());
            VERIFY_IS_TRUE(result.threw, L"Loading markup with an unresolvable {ThemeResource} key must fail.");
            VERIFY_ARE_EQUAL(c_xamlParseFailed, result.hr);
            if (expectedLocation != nullptr)
            {
                VERIFY_IS_TRUE(result.message.find(expectedLocation) != std::wstring::npos, expectedLocation);
            }
        }

        std::wstring GetRuntimeClassNameOf(Object^ value)
        {
            if (value == nullptr)
            {
                return L"<null>";
            }

            HSTRING className = nullptr;
            const HRESULT hr = reinterpret_cast<IInspectable*>(value)->GetRuntimeClassName(&className);
            if (FAILED(hr))
            {
                LOG_OUTPUT(L"GetRuntimeClassName failed: hr=0x%08x", hr);
                return L"<unavailable>";
            }

            Microsoft::WRL::Wrappers::HString classNameOwner;
            classNameOwner.Attach(className);
            return std::wstring(classNameOwner.GetRawBuffer(nullptr));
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

    bool ThemeResourceTextRouteIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ThemeResourceTextRouteIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ThemeResourceTextRouteIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ThemeResourceTextRouteIntegrationTests::ThemeResourceLookupOnTextRoute()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        // {ThemeResource} keys are resolved while the text ObjectWriter writes the markup, so this scenario uses
        // the direct text-parsing route.
        RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, false);

        // Precondition: the component file is deployed, so a LoadComponent failure below comes from its content.
        {
            bool exists = false;
            try
            {
                auto file = Concurrency::create_task(::Windows::Storage::StorageFile::GetFileFromApplicationUriAsync(
                    ref new ::Windows::Foundation::Uri(L"ms-appx:///resources/native/framework/parser/MissingThemeResourceKey.xaml"))).get();
                exists = (file != nullptr);
            }
            catch (Exception^ e)
            {
                LOG_OUTPUT(L"Component file lookup failed: 0x%08X", static_cast<unsigned int>(e->HResult));
            }
            VERIFY_IS_TRUE(exists, L"The component XAML file must be deployed with the test.");
        }

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"XamlReader.Load with a missing {ThemeResource} key.");
            auto loadResult = InvokeAndCapture([&]()
            {
                XamlReader::Load(
                    L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Background='{ThemeResource MissingThemeResourceKeyForTextRoute}' />");
            });
            VerifyParseFailure(loadResult, L"[Line: 1 Position: 75]"); // Start of the Background attribute.
            // This is the first rejected load of the test, and its diagnosis names the missing key.
            VERIFY_IS_TRUE(loadResult.message.find(L"MissingThemeResourceKeyForTextRoute") != std::wstring::npos, L"The diagnosis must name the missing key.");

            LOG_OUTPUT(L"Application.LoadComponent of a file with a missing {ThemeResource} key.");
            auto component = ref new Border();
            auto componentResult = InvokeAndCapture([&]()
            {
                Application::LoadComponent(
                    component,
                    ref new ::Windows::Foundation::Uri(L"ms-appx:///resources/native/framework/parser/MissingThemeResourceKey.xaml"),
                    ::Microsoft::UI::Xaml::Controls::Primitives::ComponentResourceLocation::Application);
            });
            // LoadComponent surfaces the parse failure without a reliable markup position in the exception message.
            VerifyParseFailure(componentResult, nullptr);
            VERIFY_IS_NULL(component->Background, L"The unresolved value must not be applied to the component.");
        });

        RunOnUIThread([&]()
        {
            String^ key = L"ThemeResourceTextRouteInsertedOpacity";
            auto appResources = Application::Current->Resources;
            VERIFY_IS_FALSE(appResources->HasKey(key));
            appResources->Insert(key, ref new Platform::Box<double>(0.25));
            auto removeResource = wil::scope_exit([&]()
            {
                if (appResources->HasKey(key))
                {
                    appResources->Remove(key);
                }
            });

            String^ markup =
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Opacity='{ThemeResource ThemeResourceTextRouteInsertedOpacity}' />";

            LOG_OUTPUT(L"{ThemeResource} referencing a double inserted into Application.Resources.");
            Border^ border = nullptr;
            auto insertedResult = InvokeAndCapture([&]()
            {
                border = safe_cast<Border^>(XamlReader::Load(markup));
            });
            LOG_OUTPUT(L"threw=%d hr=0x%08x message=%s", insertedResult.threw ? 1 : 0, insertedResult.hr, insertedResult.message.c_str());
            VERIFY_IS_FALSE(insertedResult.threw, L"A value-type resource inserted into Application.Resources must resolve.");
            VERIFY_IS_NOT_NULL(border);
            LOG_OUTPUT(L"Border.Opacity=%f", border->Opacity);
            VERIFY_IS_TRUE(std::fabs(0.25 - border->Opacity) < 1e-6, L"Opacity must come from the inserted resource.");

            LOG_OUTPUT(L"The same markup after the resource is removed.");
            appResources->Remove(key);
            auto removedResult = InvokeAndCapture([&]()
            {
                XamlReader::Load(markup);
            });
            VerifyParseFailure(removedResult, L"[Line: 1 Position:");
        });
    }

    void ThemeResourceTextRouteIntegrationTests::SetterThemeResourceValueCanBeAssignedToObjectProperty()
    {
        TestCleanupWrapper cleanup;

        RunOnBothParserRoutes([&]()
        {
            auto dictionary = safe_cast<ResourceDictionary^>(XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <SolidColorBrush x:Key='SetterValueBrush' Color='#FF008000' />"
                L"  <Style x:Key='SetterValueStyle' TargetType='Border'>"
                L"    <Setter Property='Background' Value='{ThemeResource SetterValueBrush}' />"
                L"  </Style>"
                L"</ResourceDictionary>"));
            auto style = safe_cast<Style^>(dictionary->Lookup(L"SetterValueStyle"));
            VERIFY_ARE_EQUAL(1u, style->Setters->Size);
            auto setter = safe_cast<Setter^>(style->Setters->GetAt(0));

            Object^ setterValue = nullptr;
            auto readResult = InvokeAndCapture([&]()
            {
                setterValue = setter->Value;
            });
            LOG_OUTPUT(L"Reading Setter.Value: threw=%d hr=0x%08x", readResult.threw ? 1 : 0, readResult.hr);
            VERIFY_IS_FALSE(readResult.threw);
            VERIFY_IS_NOT_NULL(setterValue, L"A {ThemeResource} setter has a value.");
            LOG_OUTPUT(L"Setter.Value runtime class: %s", GetRuntimeClassNameOf(setterValue).c_str());
            auto border = ref new Border();
            auto assignResult = InvokeAndCapture([&]()
            {
                border->SetValue(FrameworkElement::TagProperty, setterValue);
            });
            LOG_OUTPUT(L"SetValue(Tag): threw=%d hr=0x%08x message=%s", assignResult.threw ? 1 : 0, assignResult.hr, assignResult.message.c_str());
            VERIFY_IS_FALSE(assignResult.threw, L"An Object-typed property accepts the setter value.");

            auto tag = border->GetValue(FrameworkElement::TagProperty);
            LOG_OUTPUT(L"Tag runtime class: %s", GetRuntimeClassNameOf(tag).c_str());
            if (auto tagBrush = dynamic_cast<SolidColorBrush^>(tag))
            {
                LOG_OUTPUT(L"Tag brush color: A=%u R=%u G=%u B=%u", tagBrush->Color.A, tagBrush->Color.R, tagBrush->Color.G, tagBrush->Color.B);
            }
            // Only the generic Object-property round trip is part of the contract; the runtime type of the object that
            // Setter.Value exposes for a {ThemeResource} setter is deliberately not asserted.
            VERIFY_IS_TRUE(AreSameObject(setterValue, tag), L"Tag must return the object that was assigned.");
        });
    }

    void ThemeResourceTextRouteIntegrationTests::ThemeResourceInTemplateResolvesFromDefinitionScope()
    {
        TestCleanupWrapper cleanup;

        for (bool enforceXbfV2Stream : { true, false })
        {
            RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
            LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");

            Grid^ definitions = nullptr;
            ContentControl^ host = nullptr;
            RunOnUIThread([&]()
            {
                // The template and the resources it references are defined in a dictionary that is never part of the
                // tree in which the template is applied.
                definitions = safe_cast<Grid^>(XamlReader::Load(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<Grid.Resources>"
                    L"<RotateTransform x:Key='TemplateRotation' Angle='5'/>"
                    L"<SolidColorBrush x:Key='TemplateBrush' Color='Red'/>"
                    L"<Style x:Key='TemplateStyle' TargetType='Border'><Setter Property='Height' Value='12'/></Style>"
                    L"<DataTemplate x:Key='Template'>"
                    L"<Border Width='10' Style='{ThemeResource TemplateStyle}' RenderTransform='{ThemeResource TemplateRotation}' Background='{ThemeResource TemplateBrush}'/>"
                    L"</DataTemplate>"
                    L"</Grid.Resources></Grid>"));

                host = ref new ContentControl();
                host->ContentTemplate = safe_cast<DataTemplate^>(definitions->Resources->Lookup(StringReference(L"Template")));
                host->Content = L"content";
                auto root = ref new Grid();
                root->Children->Append(host);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto release = wil::scope_exit([&]()
                {
                    host = nullptr;
                    definitions = nullptr;
                    TestServices::WindowHelper->WindowContent = nullptr;
                });

                auto expectedRotation = definitions->Resources->Lookup(StringReference(L"TemplateRotation"));
                auto expectedBrush = definitions->Resources->Lookup(StringReference(L"TemplateBrush"));
                auto expectedStyle = definitions->Resources->Lookup(StringReference(L"TemplateStyle"));

                VERIFY_IS_TRUE(VisualTreeHelper::GetChildrenCount(host) > 0, L"The template must have been applied.");
                auto presenter = VisualTreeHelper::GetChild(host, 0);
                VERIFY_IS_TRUE(VisualTreeHelper::GetChildrenCount(presenter) > 0);
                auto border = dynamic_cast<Border^>(VisualTreeHelper::GetChild(presenter, 0));
                VERIFY_IS_NOT_NULL(border, L"The template content is a Border.");

                auto rotation = dynamic_cast<RotateTransform^>(border->RenderTransform);
                VERIFY_IS_NOT_NULL(rotation, L"RenderTransform must resolve to the template's RotateTransform resource.");
                LOG_OUTPUT(L"Resolved rotation angle: %f", rotation->Angle);
                VERIFY_ARE_EQUAL(5.0, rotation->Angle);
                VERIFY_IS_TRUE(AreSameObject(expectedRotation, rotation), L"The template content gets the defining dictionary's RotateTransform.");

                auto brush = dynamic_cast<SolidColorBrush^>(border->Background);
                VERIFY_IS_NOT_NULL(brush, L"Background must resolve to the template's brush resource.");
                VERIFY_ARE_EQUAL(Microsoft::UI::Colors::Red, brush->Color);
                VERIFY_IS_TRUE(AreSameObject(expectedBrush, brush), L"The template content gets the defining dictionary's brush.");

                VERIFY_IS_NOT_NULL(border->Style, L"Style must resolve to the template's Style resource.");
                VERIFY_IS_TRUE(AreSameObject(expectedStyle, border->Style), L"The template content gets the defining dictionary's Style.");
                VERIFY_ARE_EQUAL(12.0, border->Height, L"The resolved Style is applied.");
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }
} } } } } }
