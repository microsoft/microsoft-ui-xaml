// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <cmath>
#include <string>
#include <vector>
#include "MrtPackagedResourceIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ResourceLoading {

    namespace
    {
        bool AreClose(double expected, double actual)
        {
            return std::fabs(expected - actual) < 0.01;
        }

        // Verifies that the ms-appx file referenced by a FontFamily source (the part before '#') is in the package.
        void VerifyPackagedFileExists(const wchar_t* fontSource)
        {
            std::wstring fileUri(fontSource);
            fileUri = fileUri.substr(0, fileUri.find(L'#'));
            bool exists = false;
            try
            {
                auto file = Concurrency::create_task(::Windows::Storage::StorageFile::GetFileFromApplicationUriAsync(
                    ref new ::Windows::Foundation::Uri(ref new String(fileUri.c_str())))).get();
                exists = (file != nullptr);
            }
            catch (Exception^ e)
            {
                LOG_OUTPUT(L"'%s' lookup failed: 0x%08X", fileUri.c_str(), static_cast<unsigned int>(e->HResult));
            }
            LOG_OUTPUT(L"Packaged file '%s' exists: %d", fileUri.c_str(), exists ? 1 : 0);
            VERIFY_IS_TRUE(exists, L"The packaged source file must exist in the application package.");
        }
    }

    bool MrtPackagedResourceIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool MrtPackagedResourceIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool MrtPackagedResourceIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void MrtPackagedResourceIntegrationTests::FontFamilyFromPackagedNonFontFileFallsBack()
    {
        TestCleanupWrapper cleanup;

        // The first source does not exist in the package; the others are packaged XAML files that are not fonts.
        // All of them must fall back to the same font.
        const wchar_t* const fontSources[] =
        {
            L"ms-appx:///NoSuchFontFile.ttf#NoSuchFamily",
            L"ms-appx:///resources/native/framework/parser/XClassExactType.xaml#NoSuchFamily",
            L"ms-appx:///resources/native/framework/parser/MissingThemeResourceKey.xaml#NoSuchFamily",
        };

        // Precondition: the packaged sources exist in the application package (a missing file would behave like the
        // first, missing source and make the comparison meaningless).
        for (size_t i = 1; i < _countof(fontSources); i++)
        {
            VerifyPackagedFileExists(fontSources[i]);
        }

        StackPanel^ root = nullptr;
        std::vector<TextBlock^> textBlocks;

        RunOnUIThread([&]()
        {
            root = ref new StackPanel();
            for (const wchar_t* fontSource : fontSources)
            {
                auto textBlock = ref new TextBlock();
                textBlock->Text = L"Fallback";
                textBlock->FontSize = 20;
                textBlock->FontFamily = ref new FontFamily(ref new String(fontSource));
                textBlock->HorizontalAlignment = HorizontalAlignment::Left;
                root->Children->Append(textBlock);
                textBlocks.push_back(textBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto releaseElements = wil::scope_exit([&]()
            {
                textBlocks.clear();
                root = nullptr;
            });

            VERIFY_ARE_EQUAL(_countof(fontSources), textBlocks.size());
            const double referenceWidth = textBlocks[0]->ActualWidth;
            const double referenceHeight = textBlocks[0]->ActualHeight;
            for (size_t i = 0; i < textBlocks.size(); i++)
            {
                LOG_OUTPUT(L"FontFamily '%s': ActualWidth=%f ActualHeight=%f", fontSources[i], textBlocks[i]->ActualWidth, textBlocks[i]->ActualHeight);
            }

            VERIFY_IS_GREATER_THAN(referenceWidth, 0.0, L"Text with a missing font file must still render with a fallback font.");
            VERIFY_IS_GREATER_THAN(referenceHeight, 0.0);
            for (size_t i = 1; i < textBlocks.size(); i++)
            {
                VERIFY_IS_TRUE(AreClose(referenceWidth, textBlocks[i]->ActualWidth), fontSources[i]);
                VERIFY_IS_TRUE(AreClose(referenceHeight, textBlocks[i]->ActualHeight), fontSources[i]);
            }
        });
    }

} } } } } }
