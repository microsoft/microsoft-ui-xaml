// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CharacterSpacingShapingTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include "TextIntegrationTestHelpers.h"

#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        const double c_widthTolerance = 0.05;

        struct RunSpec
        {
            std::wstring text;
            bool bold;
            // Font of this Run; null keeps the TextBlock's Segoe UI.
            const wchar_t* fontFamily = nullptr;
        };

        // A Segoe UI TextBlock without wrapping whose Runs alternate weights as given (different weights are shaped
        // separately, so every Run is its own shaping group).
        xaml_controls::TextBlock^ CreateTextBlock(const std::vector<RunSpec>& runs, int characterSpacing, double fontSize)
        {
            auto block = ref new xaml_controls::TextBlock();
            block->FontFamily = ref new xaml_media::FontFamily(L"Segoe UI");
            block->FontSize = fontSize;
            block->TextWrapping = xaml::TextWrapping::NoWrap;
            block->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            block->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Black);
            block->CharacterSpacing = characterSpacing;
            for (const auto& spec : runs)
            {
                auto run = ref new xaml_docs::Run();
                run->Text = ref new Platform::String(spec.text.c_str());
                if (spec.bold)
                {
                    run->FontWeight = Microsoft::UI::Text::FontWeights::Bold;
                }
                if (spec.fontFamily)
                {
                    run->FontFamily = ref new xaml_media::FontFamily(ref new Platform::String(spec.fontFamily));
                }
                block->Inlines->Append(run);
            }
            return block;
        }

        // ActualWidth of one TextBlock per spec (font size 20), all laid out in one StackPanel.
        std::vector<double> MeasureWidths(const std::vector<std::pair<std::vector<RunSpec>, int>>& specs)
        {
            xaml_controls::StackPanel^ panel = nullptr;
            std::vector<xaml_controls::TextBlock^> blocks;
            auto releaseOnUIThread = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { panel = nullptr; blocks.clear(); });
                }
                catch (...)
                {
                }
            });

            RunOnUIThread([&]()
            {
                panel = ref new xaml_controls::StackPanel();
                for (const auto& spec : specs)
                {
                    auto block = CreateTextBlock(spec.first, spec.second, 20);
                    panel->Children->Append(block);
                    blocks.push_back(block);
                }
                TestServices::WindowHelper->WindowContent = panel;
            });
            TestServices::WindowHelper->WaitForIdle();

            std::vector<double> widths;
            RunOnUIThread([&]()
            {
                for (auto block : blocks)
                {
                    widths.push_back(block->ActualWidth);
                }
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
            return widths;
        }

        void VerifyWidth(double expected, double actual, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: width %.4f, expected %.4f", what, actual, expected);
            VERIFY_IS_LESS_THAN(std::abs(actual - expected), c_widthTolerance, what);
        }

        // Dark pixels of a black-on-white RenderTargetBitmap capture at scale 1 (TextIntegrationTestHelpers::CaptureElement
        // fails the test on a failed or partial capture).
        struct InkMap
        {
            int width = 0;
            int height = 0;
            std::vector<bool> ink;

            bool At(int x, int y) const
            {
                return x >= 0 && y >= 0 && x < width && y < height && ink[static_cast<size_t>(y) * width + x];
            }
        };

        InkMap CaptureInk(xaml::UIElement^ element)
        {
            const TextIntegrationTestHelpers::Capture capture = TextIntegrationTestHelpers::CaptureElement(element);
            InkMap map;
            map.width = capture.width;
            map.height = capture.height;
            map.ink.resize(static_cast<size_t>(map.width) * map.height);
            for (int y = 0; y < map.height; y++)
            {
                for (int x = 0; x < map.width; x++)
                {
                    BYTE b = 0, g = 0, r = 0, a = 0;
                    map.ink[static_cast<size_t>(y) * map.width + x] =
                        capture.TryGetPixel(x, y, b, g, r, a) && a > 128 && b < 128 && g < 128 && r < 128;
                }
            }
            return map;
        }

        // Font size 40 text on white with a 10 px margin, rendered with RenderTargetBitmap.
        InkMap RenderText(const std::vector<RunSpec>& runs, int characterSpacing)
        {
            xaml_controls::Border^ host = nullptr;
            auto releaseOnUIThread = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { host = nullptr; });
                }
                catch (...)
                {
                }
            });
            RunOnUIThread([&]()
            {
                host = ref new xaml_controls::Border();
                host->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
                host->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                host->VerticalAlignment = xaml::VerticalAlignment::Top;
                host->Padding = xaml::ThicknessHelper::FromUniformLength(10);
                host->Child = CreateTextBlock(runs, characterSpacing, 40);
                TestServices::WindowHelper->WindowContent = host;
            });
            TestServices::WindowHelper->WaitForIdle();
            InkMap map = CaptureInk(host);
            RunOnUIThread([&]() { TestServices::WindowHelper->WindowContent = nullptr; });
            TestServices::WindowHelper->WaitForIdle();
            return map;
        }

        struct ColumnRange
        {
            int left = -1;
            int right = -1;
        };

        // The 'index'-th run of consecutive columns that contain ink in any row: one per glyph when glyphs are spaced apart.
        ColumnRange InkColumnRun(const InkMap& map, int index)
        {
            int current = -1;
            ColumnRange range;
            bool inRun = false;
            for (int x = 0; x < map.width; x++)
            {
                bool hasInk = false;
                for (int y = 0; y < map.height && !hasInk; y++)
                {
                    hasInk = map.At(x, y);
                }
                if (hasInk && !inRun)
                {
                    current++;
                    if (current == index)
                    {
                        range.left = x;
                    }
                }
                if (!hasInk && inRun && current == index)
                {
                    range.right = x - 1;
                    return range;
                }
                inRun = hasInk;
            }
            if (inRun && current == index)
            {
                range.right = map.width - 1;
            }
            return range;
        }

        int LowestInkRow(const InkMap& map)
        {
            for (int y = map.height - 1; y >= 0; y--)
            {
                for (int x = 0; x < map.width; x++)
                {
                    if (map.At(x, y))
                    {
                        return y;
                    }
                }
            }
            return -1;
        }

        // Columns with ink strictly below 'row'.
        ColumnRange InkColumnsBelow(const InkMap& map, int row)
        {
            ColumnRange range;
            for (int x = 0; x < map.width; x++)
            {
                for (int y = row + 1; y < map.height; y++)
                {
                    if (map.At(x, y))
                    {
                        if (range.left < 0)
                        {
                            range.left = x;
                        }
                        range.right = x;
                        break;
                    }
                }
            }
            return range;
        }

        // Position of the combining dot below (U+0323) of the 'baseIndex'-th glyph of 'marked', relative to that base
        // glyph's left ink edge in 'unmarked' (the same text without the mark). The text has no descenders, so all ink
        // below the unmarked text's lowest ink row is the dot.
        int VerifyDotUnderBase(const std::vector<RunSpec>& marked, const std::vector<RunSpec>& unmarked, int baseIndex, int characterSpacing, const wchar_t* what)
        {
            const InkMap withMark = RenderText(marked, characterSpacing);
            const InkMap withoutMark = RenderText(unmarked, characterSpacing);
            const int baselineRow = LowestInkRow(withoutMark);
            const ColumnRange base = InkColumnRun(withoutMark, baseIndex);
            const ColumnRange dot = InkColumnsBelow(withMark, baselineRow);
            LOG_OUTPUT(L"%s (spacing %d): lowest unmarked ink row %d, base glyph columns %d..%d, dot columns %d..%d",
                what, characterSpacing, baselineRow, base.left, base.right, dot.left, dot.right);
            VERIFY_IS_GREATER_THAN(baselineRow, 0, what);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(base.left, 0, what);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(dot.left, 0, L"The dot below is drawn");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(dot.left, base.left, L"The dot starts inside its base glyph");
            VERIFY_IS_LESS_THAN_OR_EQUAL(dot.right, base.right, L"The dot ends inside its base glyph");
            return dot.left - base.left;
        }
    }

    bool CharacterSpacingShapingTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CharacterSpacingShapingTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CharacterSpacingShapingTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CharacterSpacingShapingTests::VerifyNegativeCharacterSpacingCollapsesAdvancesAtZero()
    {
        // Catches: negative spacing that is not clamped (advances below zero make the text narrower than its last
        // character), a clamp that keeps the spacing instead of zero, spacing applied to the paragraph's last
        // character, and a run's last character skipped although another run follows it.
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

        // At font size 20 a spacing of -100 is -2 px per character and -2000 is -40 px, more than any 'W' advance.
        const std::vector<RunSpec> regular4 = { { L"WWWW", false } };
        const std::vector<RunSpec> mixed = { { L"WW", false }, { L"WW", true } };
        const std::vector<double> widths = MeasureWidths(
        {
            { { { L"W", false } }, 0 },
            { { { L"W", true } }, 0 },
            { regular4, 0 },
            { regular4, -100 },
            { regular4, -2000 },
            { mixed, 0 },
            { mixed, -100 },
            { mixed, -2000 },
        });
        const double w = widths[0];
        const double boldW = widths[1];
        LOG_OUTPUT(L"'W' %.4f, bold 'W' %.4f", w, boldW);
        VERIFY_IS_GREATER_THAN(w, 10.0, L"Precondition: 'W' has a width");
        VERIFY_IS_GREATER_THAN(boldW, w, L"Precondition: bold 'W' is wider");

        VerifyWidth(4 * w, widths[2], L"Precondition: 'WWWW' is four 'W' advances");
        VerifyWidth(widths[2] - 3 * 2.0, widths[3], L"'WWWW' at -100: three characters are 2 px narrower");
        VerifyWidth(w, widths[4], L"'WWWW' at -2000: the first three advances collapse to zero");

        VerifyWidth(2 * w + 2 * boldW, widths[5], L"Precondition: 'WW' + bold 'WW' without spacing");
        VerifyWidth(widths[5] - 3 * 2.0, widths[6], L"'WW' + bold 'WW' at -100: the regular run's last 'W' is narrowed too");
        VerifyWidth(boldW, widths[7], L"'WW' + bold 'WW' at -2000: only the paragraph's last 'W' keeps its advance");
    }

    void CharacterSpacingShapingTests::VerifyCharacterSpacingSkipsCombiningMarksAndOghamSpaceMark()
    {
        // Catches: spacing applied to a combining mark, a mark left behind (not moved back with its base) when its base
        // gets the spacing - inside a run and for a run's last character - Ogham space marks spaced like ordinary
        // characters (with font fallback, and inside one font run where they follow a spaced letter), and letters of a
        // cursive script spaced although only its word spaces are spacing opportunities.
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

        // 'x' has no precomposed form with U+0323 COMBINING DOT BELOW, so the dot stays a separate zero-advance glyph.
        const std::vector<RunSpec> markInside = { { L"x\u0323bc", false } };
        const std::vector<RunSpec> markInsideControl = { { L"xbc", false } };
        const std::vector<RunSpec> markAtRunEnd = { { L"ax\u0323", false }, { L"cd", true } };
        const std::vector<RunSpec> markAtRunEndControl = { { L"ax", false }, { L"cd", true } };
        const std::vector<RunSpec> oghamThenX = { { L"\u1680\u1680\u1680x", false } };
        const std::vector<RunSpec> oghamBetween = { { L"a\u1680\u1680\u1680b", false } };
        // Segoe UI has no Ogham glyphs (the marks above fall back to another font and form their own run); Segoe UI
        // Historic has Latin and Ogham glyphs, so 'a', the marks and 'b' are shaped as one run.
        const std::vector<RunSpec> oghamInOneFontRun = { { L"a\u1680\u1680b", false, L"Segoe UI Historic" }, { L"x", true } };
        // Arabic SEEN, space, SEEN, space, SEEN, followed by a bold run.
        const std::vector<RunSpec> arabicWords = { { L"\u0633 \u0633 \u0633", false }, { L"x", true } };

        // At font size 20 a spacing of 500 is 10 px.
        const std::vector<double> widths = MeasureWidths(
        {
            { markInsideControl, 0 },
            { markInside, 0 },
            { markInside, 500 },
            { markAtRunEnd, 0 },
            { markAtRunEnd, 500 },
            { oghamThenX, 0 },
            { oghamThenX, 500 },
            { oghamBetween, 0 },
            { oghamBetween, 500 },
            { oghamInOneFontRun, 0 },
            { oghamInOneFontRun, 500 },
            { arabicWords, 0 },
            { arabicWords, 500 },
        });
        VerifyWidth(widths[0], widths[1], L"Precondition: the dot below adds no width");
        VerifyWidth(widths[1] + 2 * 10.0, widths[2], L"'x' + dot, 'b', 'c': spacing after 'x' and 'b' only");
        VerifyWidth(widths[3] + 3 * 10.0, widths[4], L"'a', 'x' + dot, bold 'c', 'd': spacing after 'a', 'x' and 'c' only");
        VerifyWidth(widths[5], widths[6], L"Three Ogham space marks and 'x': no spacing at all");
        VerifyWidth(widths[7] + 10.0, widths[8], L"'a', three Ogham space marks, 'b': spacing after 'a' only");
        VerifyWidth(widths[9] + 2 * 10.0, widths[10], L"'a', two Ogham space marks, 'b' in one Segoe UI Historic run, bold 'x': spacing after 'a' and 'b' only");
        VerifyWidth(widths[11] + 3 * 10.0, widths[12], L"Arabic seen, space, seen, space, seen, bold 'x': spacing after the two spaces and the run's last letter only");

        // At font size 40 a spacing of 500 is 20 px: a dot left at the spaced pen position would be 20 px to the right
        // of its base glyph.
        const int insideAt0 = VerifyDotUnderBase(markInside, markInsideControl, 0, 0, L"Dot below 'x' inside the run");
        const int insideAt500 = VerifyDotUnderBase(markInside, markInsideControl, 0, 500, L"Dot below 'x' inside the run");
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(insideAt500 - insideAt0), 1, L"The spacing does not move the dot relative to 'x'");
        const int endAt0 = VerifyDotUnderBase(markAtRunEnd, markAtRunEndControl, 1, 0, L"Dot below the run's last 'x'");
        const int endAt500 = VerifyDotUnderBase(markAtRunEnd, markAtRunEndControl, 1, 500, L"Dot below the run's last 'x'");
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(endAt500 - endAt0), 1, L"The spacing does not move the dot relative to the run's last 'x'");
    }

} } } } } }
