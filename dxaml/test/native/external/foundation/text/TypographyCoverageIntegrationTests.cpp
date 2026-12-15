// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TypographyCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Documents;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define TYPOGRAPHY_WIDEN2(x) L##x
#define TYPOGRAPHY_WIDEN(x) TYPOGRAPHY_WIDEN2(x)
// A non-default value of one Typography attached property: how to set it and whether an element has it.
#define TYPOGRAPHY_CASE(property, value) \
    { TYPOGRAPHY_WIDEN(#property) L"=" TYPOGRAPHY_WIDEN(#value), \
      [](DependencyObject^ o) { Typography::Set##property(o, value); }, \
      [](DependencyObject^ o) { return Typography::Get##property(o) == (value); } }

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        struct TypographyCase
        {
            const wchar_t* name;
            void (*apply)(DependencyObject^);
            bool (*isApplied)(DependencyObject^);
        };

        // Every non-default value of every Typography property (each enum member, both ends of the stylistic sets).
        const TypographyCase c_cases[] = {
            TYPOGRAPHY_CASE(AnnotationAlternates, 2),
            TYPOGRAPHY_CASE(EastAsianExpertForms, true),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::HojoKanji),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::Jis04),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::Jis78),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::Jis83),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::Jis90),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::NlcKanji),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::Simplified),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::Traditional),
            TYPOGRAPHY_CASE(EastAsianLanguage, FontEastAsianLanguage::TraditionalNames),
            TYPOGRAPHY_CASE(EastAsianWidths, FontEastAsianWidths::Full),
            TYPOGRAPHY_CASE(EastAsianWidths, FontEastAsianWidths::Half),
            TYPOGRAPHY_CASE(EastAsianWidths, FontEastAsianWidths::Proportional),
            TYPOGRAPHY_CASE(EastAsianWidths, FontEastAsianWidths::Quarter),
            TYPOGRAPHY_CASE(EastAsianWidths, FontEastAsianWidths::Third),
            TYPOGRAPHY_CASE(StandardLigatures, false),
            TYPOGRAPHY_CASE(ContextualLigatures, false),
            TYPOGRAPHY_CASE(DiscretionaryLigatures, true),
            TYPOGRAPHY_CASE(HistoricalLigatures, true),
            TYPOGRAPHY_CASE(StandardSwashes, 1),
            TYPOGRAPHY_CASE(ContextualSwashes, 3),
            TYPOGRAPHY_CASE(ContextualAlternates, false),
            TYPOGRAPHY_CASE(StylisticAlternates, 4),
            TYPOGRAPHY_CASE(StylisticSet1, true),
            TYPOGRAPHY_CASE(StylisticSet2, true),
            TYPOGRAPHY_CASE(StylisticSet3, true),
            TYPOGRAPHY_CASE(StylisticSet4, true),
            TYPOGRAPHY_CASE(StylisticSet5, true),
            TYPOGRAPHY_CASE(StylisticSet6, true),
            TYPOGRAPHY_CASE(StylisticSet7, true),
            TYPOGRAPHY_CASE(StylisticSet8, true),
            TYPOGRAPHY_CASE(StylisticSet9, true),
            TYPOGRAPHY_CASE(StylisticSet10, true),
            TYPOGRAPHY_CASE(StylisticSet11, true),
            TYPOGRAPHY_CASE(StylisticSet12, true),
            TYPOGRAPHY_CASE(StylisticSet13, true),
            TYPOGRAPHY_CASE(StylisticSet14, true),
            TYPOGRAPHY_CASE(StylisticSet15, true),
            TYPOGRAPHY_CASE(StylisticSet16, true),
            TYPOGRAPHY_CASE(StylisticSet17, true),
            TYPOGRAPHY_CASE(StylisticSet18, true),
            TYPOGRAPHY_CASE(StylisticSet19, true),
            TYPOGRAPHY_CASE(StylisticSet20, true),
            TYPOGRAPHY_CASE(Capitals, FontCapitals::AllSmallCaps),
            TYPOGRAPHY_CASE(Capitals, FontCapitals::SmallCaps),
            TYPOGRAPHY_CASE(Capitals, FontCapitals::AllPetiteCaps),
            TYPOGRAPHY_CASE(Capitals, FontCapitals::PetiteCaps),
            TYPOGRAPHY_CASE(Capitals, FontCapitals::Unicase),
            TYPOGRAPHY_CASE(Capitals, FontCapitals::Titling),
            TYPOGRAPHY_CASE(CapitalSpacing, true),
            TYPOGRAPHY_CASE(Kerning, false),
            TYPOGRAPHY_CASE(CaseSensitiveForms, true),
            TYPOGRAPHY_CASE(HistoricalForms, true),
            TYPOGRAPHY_CASE(Fraction, FontFraction::Stacked),
            TYPOGRAPHY_CASE(Fraction, FontFraction::Slashed),
            TYPOGRAPHY_CASE(NumeralStyle, FontNumeralStyle::Lining),
            TYPOGRAPHY_CASE(NumeralStyle, FontNumeralStyle::OldStyle),
            TYPOGRAPHY_CASE(NumeralAlignment, FontNumeralAlignment::Proportional),
            TYPOGRAPHY_CASE(NumeralAlignment, FontNumeralAlignment::Tabular),
            TYPOGRAPHY_CASE(SlashedZero, true),
            TYPOGRAPHY_CASE(MathematicalGreek, true),
            TYPOGRAPHY_CASE(Variants, FontVariants::Superscript),
            TYPOGRAPHY_CASE(Variants, FontVariants::Subscript),
            TYPOGRAPHY_CASE(Variants, FontVariants::Ordinal),
            TYPOGRAPHY_CASE(Variants, FontVariants::Inferior),
            TYPOGRAPHY_CASE(Variants, FontVariants::Ruby),
        };

        const wchar_t c_sampleText[] = L"Office ffi 1/2 0123456789 AVATAR Quick";

        // Hosts content in a vertical ScrollViewer so every line is formatted regardless of the window height.
        void SetScrollingContent(UIElement^ content)
        {
            auto scrollViewer = ref new ScrollViewer();
            scrollViewer->Content = content;
            TestServices::WindowHelper->WindowContent = scrollViewer;
        }

        RichTextBlock^ MakeRichTextBlock(double fontSize, std::initializer_list<Run^> runs)
        {
            auto rtb = ref new RichTextBlock();
            rtb->FontSize = fontSize;
            rtb->HorizontalAlignment = HorizontalAlignment::Left;
            auto paragraph = ref new Paragraph();
            for (auto run : runs)
            {
                paragraph->Inlines->Append(run);
            }
            rtb->Blocks->Append(paragraph);
            return rtb;
        }

        Run^ MakeRun(Platform::String^ text)
        {
            auto run = ref new Run();
            run->Text = text;
            return run;
        }

        struct Capture
        {
            std::vector<uint8_t> bgra;
            int width = 0;
            int height = 0;

            bool operator==(const Capture& other) const { return width == other.width && height == other.height && bgra == other.bgra; }

            // First and last pixel rows that contain ink (alpha >= 128); {-1, -1} when there is none.
            std::pair<int, int> InkRows() const
            {
                std::pair<int, int> rows{ -1, -1 };
                for (int y = 0; y < height; ++y)
                {
                    for (int x = 0; x < width; ++x)
                    {
                        const size_t alpha = (static_cast<size_t>(y) * width + x) * 4 + 3;
                        if (alpha < bgra.size() && bgra[alpha] >= 128)
                        {
                            rows.first = rows.first < 0 ? y : rows.first;
                            rows.second = y;
                            break;
                        }
                    }
                }
                return rows;
            }
        };

        // RenderTargetBitmap capture. The bitmap stays alive in by-value shared state until RenderAsync and GetPixelsAsync complete.
        Capture CaptureElement(UIElement^ element)
        {
            struct State
            {
                Imaging::RenderTargetBitmap^ bitmap = nullptr;
                ::Windows::Storage::Streams::IBuffer^ buffer = nullptr;
                bool rendered = false;
            };
            auto state = std::make_shared<State>();
            auto renderedEvent = std::make_shared<Event>();
            auto pixelsEvent = std::make_shared<Event>();
            RunOnUIThread([&]()
            {
                state->bitmap = ref new Imaging::RenderTargetBitmap();
                state->bitmap->RenderAsync(element)->Completed = ref new wf::AsyncActionCompletedHandler(
                    [state, renderedEvent](wf::IAsyncAction^, wf::AsyncStatus status)
                    {
                        state->rendered = (status == wf::AsyncStatus::Completed);
                        renderedEvent->Set();
                    });
            });
            renderedEvent->WaitForDefault();
            Capture capture;
            if (!state->rendered) { return capture; }
            RunOnUIThread([&]()
            {
                state->bitmap->GetPixelsAsync()->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                    [state, pixelsEvent](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, wf::AsyncStatus status)
                    {
                        if (status == wf::AsyncStatus::Completed) { state->buffer = operation->GetResults(); }
                        pixelsEvent->Set();
                    });
            });
            pixelsEvent->WaitForDefault();
            RunOnUIThread([&]()
            {
                if (state->buffer && state->buffer->Length == static_cast<unsigned int>(state->bitmap->PixelWidth * state->bitmap->PixelHeight * 4))
                {
                    auto bytes = ref new Platform::Array<byte>(state->buffer->Length);
                    ::Windows::Storage::Streams::DataReader::FromBuffer(state->buffer)->ReadBytes(bytes);
                    capture.bgra.assign(bytes->begin(), bytes->end());
                    capture.width = state->bitmap->PixelWidth;
                    capture.height = state->bitmap->PixelHeight;
                }
                state->bitmap = nullptr;
                state->buffer = nullptr;
            });
            return capture;
        }
    }

    bool TypographyCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TypographyCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TypographyCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TypographyCoverageIntegrationTests::VerifyRichTextBlockRunsApplyEveryTypographyFeatureValue()
    {
        TestCleanupWrapper cleanup;
        const size_t caseCount = ARRAYSIZE(c_cases);
        std::vector<Run^> styled(caseCount);
        std::vector<Run^> plain(caseCount);
        RichTextBlock^ all = nullptr;
        RichTextBlock^ joined = nullptr;
        RichTextBlock^ splitSame = nullptr;
        RichTextBlock^ splitDifferent = nullptr;

        RunOnUIThread([&]()
        {
            auto panel = ref new StackPanel();
            all = ref new RichTextBlock();
            for (size_t i = 0; i < caseCount; ++i)
            {
                auto paragraph = ref new Paragraph();
                plain[i] = MakeRun(L"plain ");
                styled[i] = MakeRun(ref new Platform::String(c_sampleText));
                auto span = ref new Span();
                c_cases[i].apply(span);
                span->Inlines->Append(styled[i]);
                paragraph->Inlines->Append(plain[i]);
                paragraph->Inlines->Append(span);
                all->Blocks->Append(paragraph);
            }
            panel->Children->Append(all);

            // Adjacent Runs whose typography is set locally (separate values that compare equal) are shaped as one unit,
            // so the kerning pair across the run boundary applies exactly as in an unsplit Run. Neither feature used here
            // changes the width of this text.
            auto local = [](Run^ run, bool historicalLigatures)
            {
                historicalLigatures ? Typography::SetHistoricalLigatures(run, true) : Typography::SetHistoricalForms(run, true);
                return run;
            };
            joined = MakeRichTextBlock(48, { local(MakeRun(L"AVAVAVAV"), true) });
            splitSame = MakeRichTextBlock(48, { local(MakeRun(L"AVAV"), true), local(MakeRun(L"AVAV"), true) });
            splitDifferent = MakeRichTextBlock(48, { local(MakeRun(L"AVAV"), true), local(MakeRun(L"AVAV"), false) });
            panel->Children->Append(joined);
            panel->Children->Append(splitSame);
            panel->Children->Append(splitDifferent);
            SetScrollingContent(panel);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            double previousTop = -1;
            for (size_t i = 0; i < caseCount; ++i)
            {
                const auto& testCase = c_cases[i];
                if (!testCase.isApplied(styled[i]) || testCase.isApplied(plain[i]))
                {
                    LOG_ERROR(L"%s: inherited by the Run in the Span=%d, by the sibling Run=%d", testCase.name, testCase.isApplied(styled[i]), testCase.isApplied(plain[i]));
                }
                // Every paragraph was formatted with its features: its line is laid out below the previous one.
                auto rect = styled[i]->ContentStart->GetCharacterRect(LogicalDirection::Forward);
                if (!(rect.Height > 0 && rect.Y > previousTop))
                {
                    LOG_ERROR(L"%s: line rect y=%.2f h=%.2f (previous top %.2f)", testCase.name, rect.Y, rect.Height, previousTop);
                }
                previousTop = rect.Y;
            }
            LOG_OUTPUT(L"Kerning across runs: joined=%.3f splitSame=%.3f splitDifferent=%.3f",
                joined->DesiredSize.Width, splitSame->DesiredSize.Width, splitDifferent->DesiredSize.Width);
            VERIFY_ARE_EQUAL(joined->DesiredSize.Width, splitSame->DesiredSize.Width);
            // Control: Runs with different typography are shaped separately and lose the kerning pair at the boundary.
            VERIFY_IS_GREATER_THAN(splitDifferent->DesiredSize.Width, joined->DesiredSize.Width);
        });
    }

    void TypographyCoverageIntegrationTests::VerifyTextBlockFastPathAppliesEveryTypographyFeatureValue()
    {
        TestCleanupWrapper cleanup;
        const size_t caseCount = ARRAYSIZE(c_cases);
        // Index 0 has default typography. Each plain-text TextBlock (DirectWrite layout) is paired with a RichTextBlock
        // (LineServices) reference that has the same text and typography.
        std::vector<TextBlock^> textBlocks(caseCount + 1);
        std::vector<RichTextBlock^> references(caseCount + 1);

        RunOnUIThread([&]()
        {
            auto panel = ref new StackPanel();
            for (size_t i = 0; i <= caseCount; ++i)
            {
                textBlocks[i] = ref new TextBlock();
                textBlocks[i]->FontSize = 20;
                textBlocks[i]->HorizontalAlignment = HorizontalAlignment::Left;
                textBlocks[i]->Text = ref new Platform::String(c_sampleText);
                references[i] = MakeRichTextBlock(20, { MakeRun(ref new Platform::String(c_sampleText)) });
                if (i > 0)
                {
                    c_cases[i - 1].apply(textBlocks[i]);
                    c_cases[i - 1].apply(references[i]);
                }
                panel->Children->Append(textBlocks[i]);
                panel->Children->Append(references[i]);
            }
            SetScrollingContent(panel);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const float defaultWidth = textBlocks[0]->DesiredSize.Width;
            VERIFY_IS_GREATER_THAN(defaultWidth, 0.0f);
            VERIFY_ARE_EQUAL(defaultWidth, references[0]->DesiredSize.Width);
            int changedWidths = 0;
            for (size_t i = 1; i <= caseCount; ++i)
            {
                const auto& testCase = c_cases[i - 1];
                const float width = textBlocks[i]->DesiredSize.Width;
                const float referenceWidth = references[i]->DesiredSize.Width;
                // Both text paths must apply the same OpenType features, so the widths agree for every value.
                if (!testCase.isApplied(textBlocks[i]) || !(width > 0) || width != referenceWidth)
                {
                    LOG_ERROR(L"%s: applied=%d TextBlock width=%.2f RichTextBlock width=%.2f", testCase.name, testCase.isApplied(textBlocks[i]), width, referenceWidth);
                }
                if (width != defaultWidth)
                {
                    LOG_OUTPUT(L"%s changes the width: %.2f (default %.2f)", testCase.name, width, defaultWidth);
                    ++changedWidths;
                }
            }
            // The comparison is only meaningful if the UI font implements some of the features (which ones is font dependent).
            VERIFY_IS_GREATER_THAN_OR_EQUAL(changedWidths, 5);
        });
    }

    void TypographyCoverageIntegrationTests::VerifyTextBlockFastPathRendersOldStyleNumerals()
    {
        TestCleanupWrapper cleanup;
        // 0: TextBlock Normal, 1: TextBlock OldStyle (DirectWrite layout), 2: RichTextBlock Normal, 3: RichTextBlock OldStyle
        // (LineServices reference). Segoe UI's default figures are lining; it also has old-style figures ('onum').
        FrameworkElement^ elements[4] = {};
        RunOnUIThread([&]()
        {
            auto panel = ref new StackPanel();
            for (int i = 0; i < 4; ++i)
            {
                FrameworkElement^ element = nullptr;
                if (i < 2)
                {
                    auto textBlock = ref new TextBlock();
                    textBlock->Text = L"0123456789";
                    textBlock->FontSize = 40;
                    textBlock->FontFamily = ref new FontFamily(L"Segoe UI");
                    element = textBlock;
                }
                else
                {
                    auto richTextBlock = MakeRichTextBlock(40, { MakeRun(L"0123456789") });
                    richTextBlock->FontFamily = ref new FontFamily(L"Segoe UI");
                    element = richTextBlock;
                }
                element->HorizontalAlignment = HorizontalAlignment::Left;
                if (i % 2 == 1)
                {
                    Typography::SetNumeralStyle(element, FontNumeralStyle::OldStyle);
                }
                elements[i] = element;
                panel->Children->Append(element);
            }
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        Capture captures[4];
        for (int i = 0; i < 4; ++i)
        {
            captures[i] = CaptureElement(elements[i]);
            const auto rows = captures[i].InkRows();
            LOG_OUTPUT(L"Element %d: %dx%d, ink rows %d..%d", i, captures[i].width, captures[i].height, rows.first, rows.second);
            VERIFY_IS_GREATER_THAN(captures[i].width, 0);
            VERIFY_IS_GREATER_THAN(rows.first, -1);
        }
        // Precondition: the reference path shows that the font implements old-style figures.
        VERIFY_IS_FALSE(captures[2] == captures[3]);
        // The DirectWrite layout requests old-style figures too: its digits change and render exactly like the reference.
        VERIFY_IS_FALSE(captures[0] == captures[1]);
        VERIFY_IS_TRUE(captures[0] == captures[2]);
        VERIFY_IS_TRUE(captures[1] == captures[3]);
    }
}}}}}}