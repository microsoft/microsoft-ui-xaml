// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ppltasks.h>
#include <string>
#include "DefaultStyleKeyResolutionIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace DefaultStyleKeyResolutionTestTypes
{
    // A Button subclass that names its built-in base type (not itself) as its default style key,
    // boxed as a TypeName (the form a .NET "DefaultStyleKey = typeof(Button)" produces).
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class BuiltInTypeNameKeyButton sealed : public Microsoft::UI::Xaml::Controls::Button
    {
    public:
        BuiltInTypeNameKeyButton()
        {
            DefaultStyleKey = ref new Platform::Box<::Windows::UI::Xaml::Interop::TypeName>(Microsoft::UI::Xaml::Controls::Button::typeid);
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Styles {

    namespace
    {
        const wchar_t* SafeData(String^ value)
        {
            return (value == nullptr) ? L"" : value->Data();
        }

        std::wstring GetTypeFullName(Object^ value)
        {
            return (value == nullptr) ? std::wstring(L"<null>") : std::wstring(value->GetType()->FullName->Data());
        }

        void LogColor(const wchar_t* label, ::Windows::UI::Color color)
        {
            LOG_OUTPUT(L"%s: A=%u R=%u G=%u B=%u", label, color.A, color.R, color.G, color.B);
        }

        bool AreColorsEqual(::Windows::UI::Color first, ::Windows::UI::Color second)
        {
            return first.A == second.A && first.R == second.R && first.G == second.G && first.B == second.B;
        }
    }

    bool DefaultStyleKeyResolutionIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DefaultStyleKeyResolutionIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DefaultStyleKeyResolutionIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DefaultStyleKeyResolutionIntegrationTests::BuiltInTypeNameDefaultStyleKeyUsesFrameworkStyle()
    {
        TestCleanupWrapper cleanup;

        Grid^ root = nullptr;
        Button^ plainButton = nullptr;
        DefaultStyleKeyResolutionTestTypes::BuiltInTypeNameKeyButton^ keyedButton = nullptr;

        RunOnUIThread([&]()
        {
            plainButton = ref new Button();
            plainButton->Content = L"Plain";
            keyedButton = ref new DefaultStyleKeyResolutionTestTypes::BuiltInTypeNameKeyButton();
            keyedButton->Content = L"Keyed";

            // A C++/CX subclass without XAML type information is hosted inside a panel rather than as the
            // window content itself.
            root = ref new Grid();
            root->Children->Append(plainButton);
            root->Children->Append(keyedButton);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto releaseElements = wil::scope_exit([&]()
            {
                keyedButton = nullptr;
                plainButton = nullptr;
                root = nullptr;
            });

            VERIFY_IS_NOT_NULL(plainButton);
            VERIFY_IS_NOT_NULL(keyedButton);
            auto plainTemplate = plainButton->Template;
            auto keyedTemplate = keyedButton->Template;
            VERIFY_IS_NOT_NULL(plainTemplate, L"A plain Button gets its template from the framework default style.");
            VERIFY_IS_NOT_NULL(keyedTemplate, L"The TypeName default style key must select a default style that provides a template.");

            String^ buttonTypeName = Button::typeid->FullName;
            LOG_OUTPUT(L"Plain template TargetType: %s, keyed template TargetType: %s",
                SafeData(plainTemplate->TargetType.Name), SafeData(keyedTemplate->TargetType.Name));
            VERIFY_ARE_EQUAL(0, String::CompareOrdinal(buttonTypeName, keyedTemplate->TargetType.Name),
                L"The applied default template must be the Button template.");
            VERIFY_ARE_EQUAL(0, String::CompareOrdinal(plainTemplate->TargetType.Name, keyedTemplate->TargetType.Name));

            const int plainChildCount = VisualTreeHelper::GetChildrenCount(plainButton);
            const int keyedChildCount = VisualTreeHelper::GetChildrenCount(keyedButton);
            LOG_OUTPUT(L"Template children: plain=%d keyed=%d", plainChildCount, keyedChildCount);
            VERIFY_ARE_EQUAL(1, keyedChildCount, L"The default template must have been applied to the subclass.");
            VERIFY_ARE_EQUAL(plainChildCount, keyedChildCount);

            const std::wstring plainRootType = GetTypeFullName(VisualTreeHelper::GetChild(plainButton, 0));
            const std::wstring keyedRootType = GetTypeFullName(VisualTreeHelper::GetChild(keyedButton, 0));
            LOG_OUTPUT(L"Template root: plain=%s keyed=%s", plainRootType.c_str(), keyedRootType.c_str());
            VERIFY_IS_TRUE(plainRootType == keyedRootType, L"Both buttons must be built from the same default template.");

            auto plainBackground = dynamic_cast<SolidColorBrush^>(plainButton->Background);
            auto keyedBackground = dynamic_cast<SolidColorBrush^>(keyedButton->Background);
            VERIFY_IS_NOT_NULL(plainBackground);
            VERIFY_IS_NOT_NULL(keyedBackground, L"The default style's Background setter must be applied to the subclass.");
            LogColor(L"Plain Background", plainBackground->Color);
            LogColor(L"Keyed Background", keyedBackground->Color);
            VERIFY_IS_TRUE(AreColorsEqual(plainBackground->Color, keyedBackground->Color),
                L"The subclass must get the same default Background as a plain Button.");
        });
    }

    void DefaultStyleKeyResolutionIntegrationTests::UnusableGenericXamlOverrideFallsBackToBuiltInStyles()
    {
        TestCleanupWrapper cleanup;
        auto resetOverride = wil::scope_exit([]()
        {
            try
            {
                RunOnUIThread([]()
                {
                    TestServices::Utilities->SetGenericXamlFilePathForMUX(nullptr);
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Failed to reset the generic.xaml override.");
            }
        });

        struct StyleFacts
        {
            std::wstring templateTargetType;
            std::wstring templateRootType;
            ::Windows::UI::Color background{};
            bool hasSolidBackground = false;
        };

        // Shows a new Button and reads what its default style produced.
        auto showButtonAndReadStyle = [](const wchar_t* label) -> StyleFacts
        {
            StyleFacts facts;
            Button^ button = nullptr;
            RunOnUIThread([&]()
            {
                button = ref new Button();
                button->Content = ref new String(label);
                auto root = ref new Grid();
                root->Children->Append(button);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                auto release = wil::scope_exit([&]()
                {
                    button = nullptr;
                    TestServices::WindowHelper->WindowContent = nullptr;
                });
                VERIFY_IS_NOT_NULL(button->Template, label);
                facts.templateTargetType = SafeData(button->Template->TargetType.Name);
                VERIFY_ARE_EQUAL(1, VisualTreeHelper::GetChildrenCount(button), L"The default template must have been applied.");
                facts.templateRootType = GetTypeFullName(VisualTreeHelper::GetChild(button, 0));
                auto background = dynamic_cast<SolidColorBrush^>(button->Background);
                facts.hasSolidBackground = (background != nullptr);
                if (background)
                {
                    facts.background = background->Color;
                }
                LOG_OUTPUT(L"%s: template for '%s', root '%s'", label, facts.templateTargetType.c_str(), facts.templateRootType.c_str());
                LogColor(label, facts.background);
            });
            TestServices::WindowHelper->WaitForIdle();
            return facts;
        };

        const StyleFacts expected = showButtonAndReadStyle(L"Built-in");
        VERIFY_IS_TRUE(expected.hasSolidBackground, L"The built-in Button style sets a solid Background.");

        // Neither override value names a readable XAML file: the package resource index lists map.html with a file path,
        // but the file is not deployed with the test package, and generic.xbf is embedded in the resource index (it has
        // no file path at all).
        const wchar_t* const overrides[] =
        {
            L"ms-appx:///Microsoft.UI.Xaml/Assets/map.html",
            L"ms-appx:///Microsoft.UI.Xaml/Themes/generic.xbf",
        };
        for (auto overrideUri : overrides)
        {
            LOG_OUTPUT(L"generic.xaml override: %s", overrideUri);

            // Precondition: there is no package file at the URI, so the override can never be read.
            HRESULT fileHr = S_OK;
            try
            {
                Concurrency::create_task(::Windows::Storage::StorageFile::GetFileFromApplicationUriAsync(
                    ref new ::Windows::Foundation::Uri(ref new String(overrideUri)))).get();
            }
            catch (Exception^ e)
            {
                fileHr = static_cast<HRESULT>(e->HResult);
            }
            LOG_OUTPUT(L"Package file lookup: 0x%08X", static_cast<unsigned int>(fileHr));
            VERIFY_ARE_EQUAL(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), fileHr, L"The override value must not name a deployed package file.");
            RunOnUIThread([&]()
            {
                // Clearing the override drops the cached framework styles, so the next control loads them again.
                TestServices::Utilities->SetGenericXamlFilePathForMUX(nullptr);
                TestServices::Utilities->SetGenericXamlFilePathForMUX(ref new String(overrideUri));
            });

            const StyleFacts actual = showButtonAndReadStyle(overrideUri);
            VERIFY_IS_TRUE(expected.templateTargetType == actual.templateTargetType, L"The built-in Button template must be used.");
            VERIFY_IS_TRUE(expected.templateRootType == actual.templateRootType, L"The template root must be the built-in one.");
            VERIFY_IS_TRUE(actual.hasSolidBackground, L"The built-in Background setter must be applied.");
            VERIFY_IS_TRUE(AreColorsEqual(expected.background, actual.background), L"The Background must be the built-in one.");
        }
    }
} } } } } }
