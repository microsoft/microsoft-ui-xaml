// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "FontCollectionIntegrationTests.h"
#include "TextLayoutTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <CustomSystemFontCollectionOverride.h>
#include <dwrite_3.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Foundation::Text::TextLayoutTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

    namespace
    {
        // A test font that is not installed on the system, deployed with the test resources.
        const wchar_t c_fontFile[] = L"kootenay.ttf";
        const wchar_t c_fontFamily[] = L"Kootenay";
        const wchar_t c_appDataFolder[] = L"FontCollectionIntegrationTests";
        const wchar_t c_sampleText[] = L"mmmmmmmm";
        const float c_fontSize = 40.0f;

        // Width of c_sampleText in the font file at 'path', computed with DWrite directly from the font's design
        // metrics; independent of XAML's font collection code.
        float ExpectedSampleWidth(const std::wstring& path)
        {
            wrl::ComPtr<IDWriteFactory> factory;
            VERIFY_SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory.GetAddressOf())));
            wrl::ComPtr<IDWriteFontFile> file;
            VERIFY_SUCCEEDED(factory->CreateFontFileReference(path.c_str(), nullptr, &file));
            wrl::ComPtr<IDWriteFontFace> face;
            VERIFY_SUCCEEDED(factory->CreateFontFace(DWRITE_FONT_FACE_TYPE_TRUETYPE, 1, file.GetAddressOf(), 0, DWRITE_FONT_SIMULATIONS_NONE, &face));

            const UINT32 codePoint = L'm';
            UINT16 glyph = 0;
            VERIFY_SUCCEEDED(face->GetGlyphIndices(&codePoint, 1, &glyph));
            VERIFY_ARE_NOT_EQUAL(static_cast<UINT16>(0), glyph, L"The test font has an 'm' glyph");
            DWRITE_GLYPH_METRICS glyphMetrics = {};
            VERIFY_SUCCEEDED(face->GetDesignGlyphMetrics(&glyph, 1, &glyphMetrics, FALSE));
            DWRITE_FONT_METRICS fontMetrics = {};
            face->GetMetrics(&fontMetrics);
            VERIFY_IS_GREATER_THAN(fontMetrics.designUnitsPerEm, static_cast<UINT16>(0));
            return static_cast<float>(wcslen(c_sampleText)) * glyphMetrics.advanceWidth * c_fontSize / fontMetrics.designUnitsPerEm;
        }

        float SampleWidth(xaml_docs::Run^ run)
        {
            return CharacterRect(run->ContentStart, static_cast<int>(wcslen(c_sampleText)), xaml_docs::LogicalDirection::Forward).X
                - CharacterRect(run->ContentStart, 0, xaml_docs::LogicalDirection::Forward).X;
        }

        // A copy of a font file in a folder of its own under <LocalFolder>\FontCollectionIntegrationTests (a new name per
        // copy, since the text stack may keep a loaded font file open). On destruction the window content is reset first,
        // then the copy and its folders are removed.
        class AppDataFontCopy
        {
        public:
            AppDataFontCopy(const std::wstring& source, const wchar_t* fileName)
                : m_fileName(fileName)
            {
                static int s_copies = 0;
                m_runFolder = std::wstring(c_appDataFolder) + L"\\" + std::to_wstring(::GetCurrentProcessId()) + L"-"
                    + std::to_wstring(::GetTickCount64()) + L"-" + std::to_wstring(++s_copies);
                std::wstring localFolder;
                RunOnUIThread([&]()
                {
                    localFolder = ::Windows::Storage::ApplicationData::Current->LocalFolder->Path->Data();
                });
                m_parent = localFolder + L"\\" + c_appDataFolder;
                m_folder = localFolder + L"\\" + m_runFolder;
                m_path = m_folder + L"\\" + fileName;
                // The destructor does not run if the constructor fails: remove what was created so far on failure.
                auto removeOnFailure = wil::scope_exit([this]() { Remove(); });
                VERIFY_IS_TRUE(::CreateDirectoryW(m_parent.c_str(), nullptr) || ::GetLastError() == ERROR_ALREADY_EXISTS);
                VERIFY_IS_TRUE(::CreateDirectoryW(m_folder.c_str(), nullptr));
                VERIFY_IS_TRUE(::CopyFileW(source.c_str(), m_path.c_str(), FALSE));
                removeOnFailure.release();
            }

            ~AppDataFontCopy()
            {
                try
                {
                    TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
                }
                catch (...)
                {
                }
                Remove();
            }

            AppDataFontCopy(const AppDataFontCopy&) = delete;
            AppDataFontCopy& operator=(const AppDataFontCopy&) = delete;

            const std::wstring& Path() const { return m_path; }

            // ms-appdata URI of 'file' (default: the copy) in the copy's folder, with the family name after '#'.
            Platform::String^ Uri(const wchar_t* family, const wchar_t* file = nullptr) const
            {
                std::wstring uriFolder = m_runFolder;
                std::replace(uriFolder.begin(), uriFolder.end(), L'\\', L'/');
                return ref new Platform::String((L"ms-appdata:///local/" + uriFolder + L"/" + (file ? file : m_fileName.c_str()) + L"#" + family).c_str());
            }

        private:
            void Remove()
            {
                if ((::DeleteFileW(m_path.c_str()) || ::GetLastError() == ERROR_FILE_NOT_FOUND) && ::RemoveDirectoryW(m_folder.c_str()))
                {
                    ::RemoveDirectoryW(m_parent.c_str());
                }
                else
                {
                    LOG_OUTPUT(L"Could not remove the copied font file (error %u)", ::GetLastError());
                }
            }

            std::wstring m_fileName;
            std::wstring m_runFolder;
            std::wstring m_parent;
            std::wstring m_folder;
            std::wstring m_path;
        };
    }

    bool FontCollectionIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool FontCollectionIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void FontCollectionIntegrationTests::VerifyAppDataFontFileIsUsedByFontFamilyUri()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 400), 1.0f);

        const std::wstring source = std::wstring(static_cast<const wchar_t*>(GetTestDeploymentDir()))
            + L"resources\\native\\external\\foundation\\graphics\\rendering\\" + c_fontFile;
        VERIFY_ARE_NOT_EQUAL(INVALID_FILE_ATTRIBUTES, ::GetFileAttributesW(source.c_str()), L"The test font is deployed");

        // Copy the font into app data, removed again on exit once the content is gone.
        AppDataFontCopy copy(source, c_fontFile);
        const float expected = ExpectedSampleWidth(copy.Path());
        LOG_OUTPUT(L"Expected width of the sample in %s: %f", c_fontFamily, expected);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_docs::Run^ appFontRun = nullptr;
        xaml_docs::Run^ missingFileRun = nullptr;
        xaml_docs::Run^ defaultFontRun = nullptr;
        RunOnUIThread([&]()
        {
            auto create = [&](Platform::String^ family)
            {
                auto block = CreateRichTextBlock(650, c_fontSize, family);
                block->TextWrapping = xaml::TextWrapping::NoWrap;
                root->Children->Append(block);
                return AppendParagraphWithRun(block, ref new Platform::String(c_sampleText));
            };
            root = CreateTopLeftPanel();
            appFontRun = create(copy.Uri(c_fontFamily));
            missingFileRun = create(copy.Uri(c_fontFamily, L"missing.ttf"));
            defaultFontRun = create(L"Segoe UI");
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const float appFont = SampleWidth(appFontRun);
            const float missingFile = SampleWidth(missingFileRun);
            const float defaultFont = SampleWidth(defaultFontRun);
            LOG_OUTPUT(L"Sample width: app font %f, missing file %f, default font %f", appFont, missingFile, defaultFont);

            VERIFY_IS_GREATER_THAN(std::abs(defaultFont - expected), 2.0f, L"The test font and the default font have different 'm' widths");
            VerifyAreClose(expected, appFont, L"Text uses the font from the app data file", 1.0f);
            VerifyAreClose(defaultFont, missingFile, L"A missing font file falls back to the default font", 1.0f);
        });
    }

    void FontCollectionIntegrationTests::VerifyAppDataFontFileResolvesTypographicFamilyName()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 400), 1.0f);

        // Segoe UI Black (deployed with the test fonts) names its family "Segoe UI Black" in the legacy font names and
        // "Segoe UI" (weight Black) in the typographic names, which XAML uses for font lookup.
        const std::wstring source = std::wstring(static_cast<const wchar_t*>(GetTestDeploymentDir()))
            + L"resources\\native\\external\\foundation\\graphics\\rendering\\seguibl.ttf";
        VERIFY_ARE_NOT_EQUAL(INVALID_FILE_ATTRIBUTES, ::GetFileAttributesW(source.c_str()), L"The test font is deployed");

        AppDataFontCopy copy(source, L"seguibl.ttf");
        const float expected = ExpectedSampleWidth(copy.Path());
        LOG_OUTPUT(L"Expected width of the sample in Segoe UI Black: %f", expected);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_docs::Run^ typographicNameRun = nullptr;
        xaml_docs::Run^ defaultFontRun = nullptr;
        RunOnUIThread([&]()
        {
            auto create = [&](Platform::String^ family)
            {
                auto block = CreateRichTextBlock(650, c_fontSize, family);
                block->TextWrapping = xaml::TextWrapping::NoWrap;
                root->Children->Append(block);
                return AppendParagraphWithRun(block, ref new Platform::String(c_sampleText));
            };
            root = CreateTopLeftPanel();
            typographicNameRun = create(copy.Uri(L"Segoe UI"));
            defaultFontRun = create(L"Segoe UI");
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const float typographicName = SampleWidth(typographicNameRun);
            const float defaultFont = SampleWidth(defaultFontRun);
            LOG_OUTPUT(L"Sample width: app font by typographic family name %f, default font %f", typographicName, defaultFont);

            VERIFY_IS_GREATER_THAN(std::abs(defaultFont - expected), 2.0f, L"Segoe UI Black and the default Segoe UI have different 'm' widths");
            VerifyAreClose(expected, typographicName, L"The typographic family name finds the face in the app data file", 1.0f);
        });
    }

    void FontCollectionIntegrationTests::VerifyFontStretchSelectsVariableFontWidth()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 700), 1.0f);

        using FontStretch = ::Windows::UI::Text::FontStretch;
        const FontStretch stretches[] = {
            FontStretch::UltraCondensed, FontStretch::ExtraCondensed, FontStretch::Condensed, FontStretch::SemiCondensed,
            FontStretch::Normal, FontStretch::SemiExpanded, FontStretch::Expanded, FontStretch::ExtraExpanded, FontStretch::UltraExpanded };
        const int stretchCount = ARRAYSIZE(stretches);

        // The test system font collection has no font with width variants, so use one with the system's Bahnschrift
        // (a variable font with a width axis) and the test Segoe UI font, in the typographic font family model.
        wchar_t windowsFonts[MAX_PATH] = {};
        VERIFY_IS_GREATER_THAN(::GetWindowsDirectoryW(windowsFonts, ARRAYSIZE(windowsFonts)), 0u);
        const std::wstring bahnschrift = std::wstring(windowsFonts) + L"\\Fonts\\bahnschrift.ttf";
        if (::GetFileAttributesW(bahnschrift.c_str()) == INVALID_FILE_ATTRIBUTES)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Bahnschrift is not installed on this machine.");
            return;
        }
        const std::wstring resources = std::wstring(static_cast<const wchar_t*>(GetTestDeploymentDir()))
            + L"resources\\native\\external\\foundation\\graphics\\rendering\\";
        wrl::ComPtr<IDWriteFactory6> factory;
        VERIFY_SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory6), reinterpret_cast<IUnknown**>(factory.GetAddressOf())));
        wrl::ComPtr<IDWriteFontSetBuilder2> builder;
        VERIFY_SUCCEEDED(factory->CreateFontSetBuilder(&builder));
        VERIFY_SUCCEEDED(builder->AddFontFile(bahnschrift.c_str()));
        VERIFY_SUCCEEDED(builder->AddFontFile((resources + L"segoeui.ttf").c_str()));
        wrl::ComPtr<IDWriteFontSet> fontSet;
        VERIFY_SUCCEEDED(builder->CreateFontSet(&fontSet));
        wrl::ComPtr<IDWriteFontCollection2> collection;
        VERIFY_SUCCEEDED(factory->CreateFontCollectionFromFontSet(fontSet.Get(), DWRITE_FONT_FAMILY_MODEL_TYPOGRAPHIC, &collection));
        CustomSystemFontCollectionOverride fontCollectionOverride(collection.Get());
        // The same font file loaded from app data (a custom font collection): FontStretch selects its widths too.
        AppDataFontCopy appDataBahnschrift(bahnschrift, L"bahnschrift.ttf");

        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_docs::Run^> stretchRuns;
        xaml_docs::Run^ appDataCondensed = nullptr;
        xaml_docs::Run^ appDataNormal = nullptr;
        RunOnUIThread([&]()
        {
            // Bahnschrift is a variable font with a width axis.
            auto widths = CreateRichTextBlock(650, c_fontSize, L"Bahnschrift");
            widths->TextWrapping = xaml::TextWrapping::NoWrap;
            for (auto stretch : stretches)
            {
                auto run = AppendParagraphWithRun(widths, ref new Platform::String(c_sampleText));
                run->FontStretch = stretch;
                stretchRuns.push_back(run);
            }
            auto appDataWidths = CreateRichTextBlock(650, c_fontSize, appDataBahnschrift.Uri(L"Bahnschrift"));
            appDataWidths->TextWrapping = xaml::TextWrapping::NoWrap;
            appDataCondensed = AppendParagraphWithRun(appDataWidths, ref new Platform::String(c_sampleText));
            appDataCondensed->FontStretch = FontStretch::Condensed;
            appDataNormal = AppendParagraphWithRun(appDataWidths, ref new Platform::String(c_sampleText));
            appDataNormal->FontStretch = FontStretch::Normal;

            root = CreateTopLeftPanel();
            root->Children->Append(widths);
            root->Children->Append(appDataWidths);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            std::vector<float> width;
            for (int i = 0; i < stretchCount; i++)
            {
                width.push_back(SampleWidth(stretchRuns[i]));
                LOG_OUTPUT(L"FontStretch %d: %f", static_cast<int>(stretches[i]), width.back());
            }
            // Bahnschrift's width axis covers 75 (Condensed) to 100 (Normal) percent: narrower requests clamp to
            // Condensed, wider ones to Normal, and SemiCondensed (87.5) is halfway, which the axis interpolates linearly.
            VERIFY_IS_LESS_THAN(width[2], width[4] - 10.0f, L"Condensed is narrower than Normal");
            VerifyAreClose(width[2], width[0], L"UltraCondensed clamps to the narrowest width");
            VerifyAreClose(width[2], width[1], L"ExtraCondensed clamps to the narrowest width");
            VerifyAreClose((width[2] + width[4]) / 2, width[3], L"SemiCondensed is halfway between Condensed and Normal");
            for (int i = 5; i < stretchCount; i++)
            {
                VerifyAreClose(width[4], width[i], L"Expanded widths clamp to the widest width");
            }

            const float appDataCondensedWidth = SampleWidth(appDataCondensed);
            const float appDataNormalWidth = SampleWidth(appDataNormal);
            LOG_OUTPUT(L"App data Bahnschrift: Condensed %f, Normal %f", appDataCondensedWidth, appDataNormalWidth);
            VERIFY_IS_LESS_THAN(appDataCondensedWidth, appDataNormalWidth - 10.0f, L"App data font: Condensed is narrower than Normal");
            VerifyAreClose(width[2], appDataCondensedWidth, L"App data font: same Condensed width as the system font collection");
            VerifyAreClose(width[4], appDataNormalWidth, L"App data font: same Normal width as the system font collection");
        });
    }

    } }
} } } }
