// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include "FileLoader.h"
#include "CompileBindingTests.h"
#include "CustomTypes.XamlTypeInfo.g.h"
#include "XamlCompilerPage.xaml.h"

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Shapes;
using namespace Microsoft::UI::Xaml::Data;
using namespace test_infra;

DEFINE_GUID(CLSID_TEST_TAP, 0x6228CA0A, 0xCDD7, 0x433E, 0x98, 0x54, 0x9A, 0xD5, 0x07, 0x75, 0x4F, 0x83);

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {  
    namespace XamlCompiler {

        bool CompileBindingTestsCpp::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();

            // Ensure our metadata and custom DPs are registered
            m_provider.reset(new XamlMetadataProviderOverrider(
                ref new MetadataProvider));
            return true;
        }

        bool CompileBindingTestsCpp::TestCleanup()
        {
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void CompileBindingTestsCpp::OneTimeBindingTest()
        {
            TestCleanupWrapper cleanup;

            ::CustomTypes::XamlCompilerPage^ rootPage;
            RunOnUIThread([&]()
            {
                rootPage = ref new ::CustomTypes::XamlCompilerPage();
                Application::LoadComponent(
                    rootPage,
                    // This page is binplaced during the build process and is actually the XBF file.
                    ref new ::Windows::Foundation::Uri("ms-appx:///resources/native/tools/XamlCompilerPage.xaml"),
                    Primitives::ComponentResourceLocation::Application);

                VERIFY_IS_NOT_NULL(rootPage);

                TestServices::WindowHelper->WindowContent = rootPage;
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                TextBlock^ textBlock1 = safe_cast<TextBlock^> (rootPage->FindName(L"textBlock1"));
                VERIFY_IS_NOT_NULL(textBlock1);
                Platform::String^ expectedText = L"Chester";
                Platform::String^ actualText = textBlock1->Text;
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(expectedText, actualText) == 0);

            });

        }

        void CompileBindingTestsCpp::DeferredBindingTest()
        {
            TestCleanupWrapper cleanup;

            ::CustomTypes::XamlCompilerPage^ rootPage;
            TextBlock^ firstInstance;
            RunOnUIThread([&]()
            {
                rootPage = ref new ::CustomTypes::XamlCompilerPage();
                Application::LoadComponent(
                    rootPage,
                    // This page is binplaced during the build process and is actually the XBF file.
                    ref new ::Windows::Foundation::Uri("ms-appx:///resources/native/tools/XamlCompilerPage.xaml"),
                    Primitives::ComponentResourceLocation::Application);

                VERIFY_IS_NOT_NULL(rootPage);

                TestServices::WindowHelper->WindowContent = rootPage;
            });

            TestServices::WindowHelper->WaitForIdle();

            // Look for the element in the tree rather than with FindName, which would load it.
            // The stored font family and size of the bindings are not set when the element is loaded, and their defaults are not valid values.
            RunOnUIThread([&]()
            {
                auto textBlock = dynamic_cast<TextBlock^>(TreeHelper::GetVisualChildByName(rootPage, L"deferredTextBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
                VERIFY_IS_NOT_NULL(textBlock->FontFamily);
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"Consolas", textBlock->FontFamily->Source) == 0);
                VERIFY_ARE_EQUAL(20.0, textBlock->FontSize);
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"Chester", textBlock->Text) == 0);

                // Unload the element without the generated helper, which copies the values of the element,
                // so that its values are only the ones that were stored by the bindings.
                firstInstance = textBlock;
                ::Microsoft::UI::Xaml::Markup::XamlMarkupHelper::UnloadObject(textBlock);
            });

            TestServices::WindowHelper->WaitForIdle();

            // Loading it again without evaluating the bindings gives it the values the bindings assigned.
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(rootPage, L"deferredTextBlock"));

                rootPage->FindName(L"deferredTextBlock");
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto textBlock = dynamic_cast<TextBlock^>(TreeHelper::GetVisualChildByName(rootPage, L"deferredTextBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
                VERIFY_IS_FALSE(firstInstance == textBlock);
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"Consolas", textBlock->FontFamily->Source) == 0);
                VERIFY_ARE_EQUAL(20.0, textBlock->FontSize);
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"Chester", textBlock->Text) == 0);

                // Change the value of the element, and unload it without evaluating the bindings.
                textBlock->FontSize = 25;
                textBlock->Text = L"Changed";
                rootPage->UnloadDeferredTextBlock();
            });

            TestServices::WindowHelper->WaitForIdle();

            // Loading it again without evaluating the bindings gives it the value it had when it was unloaded.
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(rootPage, L"deferredTextBlock"));

                rootPage->FindName(L"deferredTextBlock");
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto textBlock = dynamic_cast<TextBlock^>(TreeHelper::GetVisualChildByName(rootPage, L"deferredTextBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
                VERIFY_ARE_EQUAL(25.0, textBlock->FontSize);
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"Changed", textBlock->Text) == 0);
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"Consolas", textBlock->FontFamily->Source) == 0);

                rootPage->showDeferred = false;
                rootPage->UpdateBindings();
            });

            TestServices::WindowHelper->WaitForIdle();

            // Change the font size while the element is unloaded, then load it again without evaluating
            // the bindings, so that the value comes from the one stored for the element.
            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(rootPage, L"deferredTextBlock"));

                rootPage->deferredFontSize = 30;
                rootPage->UpdateBindings();
                rootPage->FindName(L"deferredTextBlock");
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                auto textBlock = dynamic_cast<TextBlock^>(TreeHelper::GetVisualChildByName(rootPage, L"deferredTextBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
                VERIFY_ARE_EQUAL(30.0, textBlock->FontSize);
            });
        }

        void CompileBindingTestsCpp::DeferredBindingInheritedValueTest()
        {
            TestCleanupWrapper cleanup;

            ::CustomTypes::XamlCompilerPage^ rootPage;
            RunOnUIThread([&]()
            {
                rootPage = ref new ::CustomTypes::XamlCompilerPage();
                Application::LoadComponent(
                    rootPage,
                    // This page is binplaced during the build process and is actually the XBF file.
                    ref new ::Windows::Foundation::Uri("ms-appx:///resources/native/tools/XamlCompilerPage.xaml"),
                    Primitives::ComponentResourceLocation::Application);

                VERIFY_IS_NOT_NULL(rootPage);

                rootPage->FontSize = 30;
                TestServices::WindowHelper->WindowContent = rootPage;
            });

            TestServices::WindowHelper->WaitForIdle();

            // The binding of the font size never produces a value, so the element inherits it from the page. Look for the element in the tree
            // rather than with FindName, which would load it.
            auto verifyInherited = [&](double expectedFontSize)
            {
                auto textBlock = dynamic_cast<TextBlock^>(TreeHelper::GetVisualChildByName(rootPage, L"inheritedTextBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
                VERIFY_IS_TRUE(textBlock->ReadLocalValue(TextBlock::FontSizeProperty) == DependencyProperty::UnsetValue);
                VERIFY_ARE_EQUAL(expectedFontSize, textBlock->FontSize);
                VERIFY_IS_TRUE(Platform::String::CompareOrdinal(L"Chester", textBlock->Text) == 0);
            };

            RunOnUIThread([&]()
            {
                verifyInherited(30.0);

                rootPage->showInherited = false;
                rootPage->UpdateBindings();
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(rootPage, L"inheritedTextBlock"));

                rootPage->showInherited = true;
                rootPage->UpdateBindings();
            });

            TestServices::WindowHelper->WaitForIdle();

            // After being loaded again, the element must still follow the page and not have a local font size.
            RunOnUIThread([&]()
            {
                verifyInherited(30.0);

                rootPage->FontSize = 40;
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                verifyInherited(40.0);
            });
        }
    }
}}}}}
