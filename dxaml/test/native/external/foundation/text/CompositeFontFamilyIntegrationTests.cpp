// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CompositeFontFamilyIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <dwrite.h>
#include <xmllite.h>

#include <cmath>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        // Text widths are computed in fixed-point text units, so allow half a pixel.
        const float c_layoutTolerance = 0.5f;

        void VerifyAreClose(float expected, float actual, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: expected %f, actual %f", what, expected, actual);
            VERIFY_IS_TRUE(std::abs(expected - actual) <= c_layoutTolerance, what);
        }

        void VerifyAreDifferent(float first, float second, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: %f vs %f", what, first, second);
            VERIFY_IS_GREATER_THAN(std::abs(first - second), 2.0f, what);
        }

        // Whether the installed font family has a glyph for 'character' (false when the family is not installed).
        bool FamilyHasCharacter(const wchar_t* family, UINT32 character)
        {
            wrl::ComPtr<IDWriteFactory> factory;
            wrl::ComPtr<IDWriteFontCollection> fonts;
            wrl::ComPtr<IDWriteFontFamily> fontFamily;
            wrl::ComPtr<IDWriteFont> font;
            UINT32 index = 0;
            BOOL exists = FALSE;
            BOOL hasCharacter = FALSE;
            return SUCCEEDED(::DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory.GetAddressOf())))
                && SUCCEEDED(factory->GetSystemFontCollection(&fonts))
                && SUCCEEDED(fonts->FindFamilyName(family, &index, &exists)) && exists
                && SUCCEEDED(fonts->GetFontFamily(index, &fontFamily))
                && SUCCEEDED(fontFamily->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font))
                && SUCCEEDED(font->HasCharacter(character, &hasCharacter)) && hasCharacter;
        }
    }

    bool CompositeFontFamilyIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CompositeFontFamilyIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CompositeFontFamilyIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CompositeFontFamilyIntegrationTests::VerifyFontFamilyNameEscapesAreDecoded()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 700), 1.0f);

        enum FontCase
        {
            Consolas, Palatino, Arial, UnknownFamily,
            EscapedUpperHex, EscapedLowerHexF, EscapedLowerHexE, EscapedLowerHexA, EscapedNine, EscapedSpace,
            CommaList, DoubledComma, EscapedComma,
            CaseCount
        };
        // The FontFamily syntax decodes "%nn" (two hex digits) in family names, splits families at a single ',' and
        // reads ",," as a literal comma inside a family name. All fonts used here are in the test font collection.
        // The escaped names differ from each other also when compared ignoring case, so each one is decoded on its own.
        const wchar_t* const families[CaseCount] = {
            L"Consolas", L"Palatino Linotype", L"Arial", L"No Such Family",
            L"C%6Fnsolas", L"Cons%6flas", L"Co%6esolas", L"Arial%0a", L"Ar%69al", L"Palatino%20Linotype",
            L"Consolas, Arial", L"Arial,,Consolas", L"Consolas%2C%20Arial" };

        std::vector<xaml_docs::Run^> runs(CaseCount);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            for (int i = 0; i < CaseCount; i++)
            {
                auto richTextBlock = ref new xaml_controls::RichTextBlock();
                richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
                richTextBlock->FontSize = 20;
                richTextBlock->FontFamily = ref new xaml_media::FontFamily(ref new Platform::String(families[i]));
                runs[i] = ref new xaml_docs::Run();
                runs[i]->Text = L"MMMMiiii";
                auto paragraph = ref new xaml_docs::Paragraph();
                paragraph->Inlines->Append(runs[i]);
                richTextBlock->Blocks->Append(paragraph);
                root->Children->Append(richTextBlock);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<float> wideWidths(CaseCount);
        std::vector<float> totalWidths(CaseCount);
        RunOnUIThread([&]()
        {
            for (int i = 0; i < CaseCount; i++)
            {
                const float start = runs[i]->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward).X;
                wideWidths[i] = runs[i]->ContentStart->GetPositionAtOffset(4, xaml_docs::LogicalDirection::Forward)
                    ->GetCharacterRect(xaml_docs::LogicalDirection::Backward).X - start;
                totalWidths[i] = runs[i]->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Backward).X - start;
                LOG_OUTPUT(L"'%s': MMMM %f, MMMMiiii %f", families[i], wideWidths[i], totalWidths[i]);
            }
        });

        // Precondition: the reference families lay out the sample differently from each other.
        VerifyAreClose(wideWidths[Consolas] * 2, totalWidths[Consolas], L"Consolas is monospaced");
        VerifyAreDifferent(totalWidths[Consolas], totalWidths[Palatino], L"Consolas and Palatino Linotype differ");
        VerifyAreDifferent(totalWidths[Consolas], totalWidths[Arial], L"Consolas and Arial differ");
        VerifyAreDifferent(totalWidths[Palatino], totalWidths[Arial], L"Palatino Linotype and Arial differ");
        VerifyAreDifferent(totalWidths[Consolas], totalWidths[UnknownFamily], L"Consolas and the fallback font differ");
        VerifyAreDifferent(totalWidths[Arial], totalWidths[UnknownFamily], L"Arial and the fallback font differ");

        // "%6F" (digit + upper-case hex), "%6f", "%6e" (lower-case hex) decode to 'o', 'o' and 'n'; "%69" (digit 9) to
        // 'i', "%20" (digit 0) to ' ' and "%0a" (lower-case hex a) to a line feed, which is trimmed like other whitespace.
        for (int i : { EscapedUpperHex, EscapedLowerHexF, EscapedLowerHexE })
        {
            VerifyAreClose(wideWidths[Consolas], wideWidths[i], families[i]);
            VerifyAreClose(totalWidths[Consolas], totalWidths[i], families[i]);
        }
        for (int i : { EscapedLowerHexA, EscapedNine })
        {
            VerifyAreClose(wideWidths[Arial], wideWidths[i], families[i]);
            VerifyAreClose(totalWidths[Arial], totalWidths[i], families[i]);
        }
        VerifyAreClose(wideWidths[Palatino], wideWidths[EscapedSpace], families[EscapedSpace]);
        VerifyAreClose(totalWidths[Palatino], totalWidths[EscapedSpace], families[EscapedSpace]);

        // A single comma separates families: the first one that exists is used.
        VerifyAreClose(totalWidths[Consolas], totalWidths[CommaList], families[CommaList]);

        // ",," is a comma inside one family name ("Arial,Consolas"), which is not installed, so the text uses the
        // fallback font: neither Arial nor Consolas.
        VerifyAreClose(totalWidths[UnknownFamily], totalWidths[DoubledComma], families[DoubledComma]);
        VerifyAreDifferent(totalWidths[Arial], totalWidths[DoubledComma], L"Doubled comma is not Arial");
        VerifyAreDifferent(totalWidths[Consolas], totalWidths[DoubledComma], L"Doubled comma is not Consolas");

        // Escapes are decoded after the list is split: "%2C" yields the single family name "Consolas, Arial".
        VerifyAreClose(totalWidths[UnknownFamily], totalWidths[EscapedComma], families[EscapedComma]);
        VerifyAreDifferent(totalWidths[Consolas], totalWidths[EscapedComma], L"Escaped comma is not a family separator");
    }

    void CompositeFontFamilyIntegrationTests::VerifyNumberSubstitutedSeparatorsLayOutLikeNativeDigits()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        // bn-BD uses native digit substitution with Bengali digits and '.'/',' separators in the system locale data.
        int digitSubstitution = -1;
        const int read = ::GetLocaleInfoEx(L"bn-BD", LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
            reinterpret_cast<LPWSTR>(&digitSubstitution), sizeof(digitSubstitution) / sizeof(wchar_t));
        wchar_t nativeDigits[11] = {};
        wchar_t decimalSeparator[5] = {};
        wchar_t groupSeparator[5] = {};
        ::GetLocaleInfoEx(L"bn-BD", LOCALE_SNATIVEDIGITS, nativeDigits, ARRAYSIZE(nativeDigits));
        ::GetLocaleInfoEx(L"bn-BD", LOCALE_SDECIMAL, decimalSeparator, ARRAYSIZE(decimalSeparator));
        ::GetLocaleInfoEx(L"bn-BD", LOCALE_STHOUSAND, groupSeparator, ARRAYSIZE(groupSeparator));
        LOG_OUTPUT(L"bn-BD digit substitution %d, native zero U+%04X, decimal '%s', group '%s'", digitSubstitution,
            static_cast<unsigned int>(nativeDigits[0]), decimalSeparator, groupSeparator);
        if (read == 0 || digitSubstitution != 2 || nativeDigits[0] != L'\u09E6' ||
            wcscmp(decimalSeparator, L".") != 0 || wcscmp(groupSeparator, L",") != 0)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"bn-BD does not use native Bengali digits with '.' and ',' separators on this machine.");
            return;
        }

        // ks-Arab-IN also substitutes native digits but has a Latin decimal separator ('.') and an Arabic group separator
        // (U+060C ARABIC COMMA). Consolas has '.' but not U+060C, Segoe UI has both.
        int ksDigitSubstitution = -1;
        const int ksRead = ::GetLocaleInfoEx(L"ks-Arab-IN", LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
            reinterpret_cast<LPWSTR>(&ksDigitSubstitution), sizeof(ksDigitSubstitution) / sizeof(wchar_t));
        wchar_t ksDecimal[5] = {};
        wchar_t ksGroup[5] = {};
        ::GetLocaleInfoEx(L"ks-Arab-IN", LOCALE_SDECIMAL, ksDecimal, ARRAYSIZE(ksDecimal));
        ::GetLocaleInfoEx(L"ks-Arab-IN", LOCALE_STHOUSAND, ksGroup, ARRAYSIZE(ksGroup));
        const bool consolasHasArabicComma = FamilyHasCharacter(L"Consolas", 0x060C);
        const bool segoeHasArabicComma = FamilyHasCharacter(L"Segoe UI", 0x060C);
        LOG_OUTPUT(L"ks-Arab-IN digit substitution %d, decimal U+%04X, group U+%04X; U+060C in Consolas %d, in Segoe UI %d", ksDigitSubstitution,
            static_cast<unsigned int>(ksDecimal[0]), static_cast<unsigned int>(ksGroup[0]), consolasHasArabicComma, segoeHasArabicComma);
        // Environment precondition for the ks-Arab-IN comparison only; the bn-BD checks run either way.
        const bool ksComparable = ksRead != 0 && ksDigitSubstitution == 2 && wcscmp(ksDecimal, L".") == 0 && wcscmp(ksGroup, L"\u060C") == 0 &&
            !consolasHasArabicComma && segoeHasArabicComma;

        // Runs 0-2 are in a Segoe UI RichTextBlock; runs 3-5 in a "Consolas, Segoe UI" one (run 4 and 5 override the family).
        const int runCount = 6;
        const wchar_t* const names[runCount] = { L"en-US digits", L"bn-BD digits", L"Bengali digits", L"ks-Arab-IN", L"Consolas", L"Segoe UI" };
        const wchar_t* const texts[runCount] = { L"1,234.5", L"1,234.5", L"\u09E7,\u09E8\u09E9\u09EA.\u09EB", L"1,234.5", L"1,234.5", L"1,234.5" };
        const wchar_t* const languages[runCount] = { L"en-US", L"bn-BD", L"en-US", L"ks-Arab-IN", L"en-US", L"en-US" };
        const wchar_t* const runFamilies[runCount] = { nullptr, nullptr, nullptr, nullptr, L"Consolas", L"Segoe UI" };
        std::vector<xaml_docs::Run^> runs(runCount);
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            const wchar_t* const blockFamilies[] = { L"Segoe UI", L"Consolas, Segoe UI" };
            for (const wchar_t* blockFamily : blockFamilies)
            {
                auto richTextBlock = ref new xaml_controls::RichTextBlock();
                richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
                richTextBlock->FontSize = 20;
                richTextBlock->FontFamily = ref new xaml_media::FontFamily(ref new Platform::String(blockFamily));
                root->Children->Append(richTextBlock);
            }
            for (int i = 0; i < runCount; i++)
            {
                runs[i] = ref new xaml_docs::Run();
                runs[i]->Text = ref new Platform::String(texts[i]);
                runs[i]->Language = ref new Platform::String(languages[i]);
                if (runFamilies[i])
                {
                    runs[i]->FontFamily = ref new xaml_media::FontFamily(ref new Platform::String(runFamilies[i]));
                }
                auto paragraph = ref new xaml_docs::Paragraph();
                paragraph->Inlines->Append(runs[i]);
                safe_cast<xaml_controls::RichTextBlock^>(root->Children->GetAt(i < 3 ? 0 : 1))->Blocks->Append(paragraph);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Caret advance from the run start to each of its 7 trailing character edges.
        const int length = 7;
        std::vector<std::vector<float>> advances(runCount);
        RunOnUIThread([&]()
        {
            for (int i = 0; i < runCount; i++)
            {
                const float origin = runs[i]->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward).X;
                for (int k = 1; k <= length; k++)
                {
                    advances[i].push_back(runs[i]->ContentStart->GetPositionAtOffset(k, xaml_docs::LogicalDirection::Forward)
                        ->GetCharacterRect(xaml_docs::LogicalDirection::Backward).X - origin);
                }
            }
            for (int k = 0; k < length; k++)
            {
                LOG_OUTPUT(L"caret %d: %s %f, %s %f, %s %f, %s %f, %s %f, %s %f", k + 1, names[0], advances[0][k], names[1], advances[1][k],
                    names[2], advances[2][k], names[3], advances[3][k], names[4], advances[4][k], names[5], advances[5][k]);
            }
        });
        for (const auto& runAdvances : advances)
        {
            VERIFY_ARE_EQUAL(static_cast<size_t>(length), runAdvances.size());
        }

        // Precondition: Western and Bengali digits have different widths.
        LOG_OUTPUT(L"Western vs Bengali after \"1,234\": %f vs %f", advances[0][4], advances[2][4]);
        VERIFY_IS_GREATER_THAN(std::abs(advances[0][4] - advances[2][4]), 1.0f, L"Western and Bengali digits differ");

        // Every digit of the bn-BD run is shown as the Bengali digit and both separators stay in place.
        for (int k = 0; k < length; k++)
        {
            VerifyAreClose(advances[2][k], advances[1][k], names[1]);
        }

        if (!ksComparable)
        {
            LOG_OUTPUT(L"Skipping the ks-Arab-IN separator comparison: the ks-Arab-IN separators or the Consolas/Segoe UI coverage of U+060C differ on this machine.");
            return;
        }

        // Font fallback for a substituted separator follows the locale separator it stands for. Character advances
        // (offsets: ',' is character 1, '.' is character 5) of the ks-Arab-IN run vs. the Consolas run (the Segoe UI run
        // is logged for reference).
        auto characterAdvance = [&](int run, int index) { return advances[run][index] - (index > 0 ? advances[run][index - 1] : 0.0f); };
        const int ks = 3, consolas = 4, comma = 1, dot = 5;
        // The decimal separator '.' is in Consolas, so the '.' keeps the base font.
        VerifyAreClose(characterAdvance(consolas, dot), characterAdvance(ks, dot), L"ks-Arab-IN '.' is drawn with Consolas");
        // The group separator U+060C is not in Consolas, so the ',' standing for it is drawn with a font that has U+060C
        // (Consolas is monospaced: every Consolas glyph has the same advance).
        VerifyAreDifferent(characterAdvance(consolas, comma), characterAdvance(ks, comma), L"ks-Arab-IN ',' is not drawn with Consolas");
    }

    void CompositeFontFamilyIntegrationTests::VerifyInvalidFontFamilyEscapeFailsMeasure()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        struct MeasureCase
        {
            const wchar_t* family;
            int reference; // index of the unescaped family whose width the name must have; -1 when Measure must fail
            HRESULT hr;
            float width;
        };
        // Each invalid escape uses a character right next to a valid hex digit range ('/' and ':' around 0-9, '`' and 'g'
        // around a-f, '@' and 'G' around A-F) in either position of the escape. Each valid name uses a different boundary
        // digit (0, 9, a, f, F); escaped names that differ only in letter case are not decoded twice, so they are distinct.
        MeasureCase cases[] = {
            { L"Arial", -1, E_PENDING, 0 },
            { L"Consolas", -1, E_PENDING, 0 },
            { L"Palatino Linotype", -1, E_PENDING, 0 },
            { L"Palatino%20Linotype", 2, E_PENDING, 0 },
            { L"Ar%69al", 0, E_PENDING, 0 },
            { L"Arial%0a", 0, E_PENDING, 0 },
            { L"Cons%6flas", 1, E_PENDING, 0 },
            { L"C%6Fnsolas", 1, E_PENDING, 0 },
            { L"Arial%/0", -1, E_PENDING, 0 },
            { L"Arial%:0", -1, E_PENDING, 0 },
            { L"Arial%`0", -1, E_PENDING, 0 },
            { L"Arial%g0", -1, E_PENDING, 0 },
            { L"Arial%@0", -1, E_PENDING, 0 },
            { L"Arial%G0", -1, E_PENDING, 0 },
            { L"Arial%0/", -1, E_PENDING, 0 },
            { L"Arial%0:", -1, E_PENDING, 0 },
            { L"Arial%0`", -1, E_PENDING, 0 },
            { L"Arial%0g", -1, E_PENDING, 0 },
            { L"Arial%0@", -1, E_PENDING, 0 },
            { L"Arial%0G", -1, E_PENDING, 0 },
        };
        const size_t referenceCount = 3;

        // Measured outside the tree, so a failing measure surfaces as an exception of Measure() instead of a layout error.
        RunOnUIThread([&]()
        {
            for (auto& measureCase : cases)
            {
                auto richTextBlock = ref new xaml_controls::RichTextBlock();
                richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
                richTextBlock->FontSize = 20;
                richTextBlock->FontFamily = ref new xaml_media::FontFamily(ref new Platform::String(measureCase.family));
                auto run = ref new xaml_docs::Run();
                run->Text = L"MMMMiiii";
                auto paragraph = ref new xaml_docs::Paragraph();
                paragraph->Inlines->Append(run);
                richTextBlock->Blocks->Append(paragraph);
                try
                {
                    richTextBlock->Measure(wf::Size(1000, 1000));
                    measureCase.hr = S_OK;
                    measureCase.width = richTextBlock->DesiredSize.Width;
                }
                catch (Platform::Exception^ e)
                {
                    measureCase.hr = e->HResult;
                }
            }
        });
        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);

        for (const auto& measureCase : cases)
        {
            LOG_OUTPUT(L"'%s': Measure 0x%08x, width %f", measureCase.family, static_cast<unsigned int>(measureCase.hr), measureCase.width);
        }
        for (size_t i = 0; i < referenceCount; i++)
        {
            VERIFY_ARE_EQUAL(S_OK, cases[i].hr, cases[i].family);
        }
        // Precondition: the reference families measure the sample differently from each other.
        VerifyAreDifferent(cases[0].width, cases[1].width, L"Arial and Consolas differ");
        VerifyAreDifferent(cases[0].width, cases[2].width, L"Arial and Palatino Linotype differ");
        VerifyAreDifferent(cases[1].width, cases[2].width, L"Consolas and Palatino Linotype differ");

        for (size_t i = referenceCount; i < ARRAYSIZE(cases); i++)
        {
            if (cases[i].reference >= 0)
            {
                VERIFY_ARE_EQUAL(S_OK, cases[i].hr, cases[i].family);
                VerifyAreClose(cases[cases[i].reference].width, cases[i].width, cases[i].family);
            }
            else
            {
                VERIFY_ARE_EQUAL(WC_E_HEXDIGIT, cases[i].hr, cases[i].family);
            }
        }
    }

} } } } } }
