// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextLayoutCallbacksIntegrationTests.h"
#include "TextLayoutTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <dwrite_3.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Foundation::Text::TextLayoutTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

    namespace
    {
        // "shalom olam" in Hebrew letters.
        const wchar_t c_hebrewText[] = L"\u05E9\u05DC\u05D5\u05DD \u05E2\u05D5\u05DC\u05DD";

        // Visual (root-relative) horizontal extent of every caret position of 'run'.
        struct Extent
        {
            float left;
            float right;
        };

        Extent RunExtent(xaml::UIElement^ owner, xaml::UIElement^ root, xaml_docs::Run^ run)
        {
            auto transform = owner->TransformToVisual(root);
            const int length = static_cast<int>(run->Text->Length());
            Extent extent{ FLT_MAX, -FLT_MAX };
            for (int i = 0; i <= length; i++)
            {
                for (auto direction : { xaml_docs::LogicalDirection::Forward, xaml_docs::LogicalDirection::Backward })
                {
                    const wf::Rect bounds = transform->TransformBounds(CharacterRect(run->ContentStart, i, direction));
                    extent.left = (std::min)(extent.left, bounds.X);
                    extent.right = (std::max)(extent.right, bounds.X + bounds.Width);
                }
            }
            return extent;
        }

        // X of the caret position 'offset' characters into 'run', relative to the position before its first character.
        float AdvanceTo(xaml_docs::Run^ run, int offset)
        {
            const float origin = CharacterRect(run->ContentStart, 0, xaml_docs::LogicalDirection::Forward).X;
            return CharacterRect(run->ContentStart, offset, xaml_docs::LogicalDirection::Forward).X - origin;
        }

        void LoadContent(xaml::UIElement^ content)
        {
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = content;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        // Design metrics of the glyph that the deployed test font 'fontFile' maps 'ch' to, read with DWrite directly from
        // the font file. 'glyph' is 0 when the font has no glyph for the character.
        struct GlyphDesignMetrics
        {
            UINT16 glyph;
            DWRITE_GLYPH_METRICS metrics;
            UINT16 designUnitsPerEm;
        };

        GlyphDesignMetrics ReadGlyphDesignMetrics(const wchar_t* fontFile, wchar_t ch)
        {
            const std::wstring path = std::wstring(static_cast<const wchar_t*>(GetTestDeploymentDir()))
                + L"resources\\native\\external\\foundation\\graphics\\rendering\\" + fontFile;
            wrl::ComPtr<IDWriteFactory> factory;
            VERIFY_SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory.GetAddressOf())));
            wrl::ComPtr<IDWriteFontFile> file;
            VERIFY_SUCCEEDED(factory->CreateFontFileReference(path.c_str(), nullptr, &file));
            wrl::ComPtr<IDWriteFontFace> face;
            VERIFY_SUCCEEDED(factory->CreateFontFace(DWRITE_FONT_FACE_TYPE_TRUETYPE, 1, file.GetAddressOf(), 0, DWRITE_FONT_SIMULATIONS_NONE, &face));
            GlyphDesignMetrics result = {};
            const UINT32 codePoint = ch;
            VERIFY_SUCCEEDED(face->GetGlyphIndices(&codePoint, 1, &result.glyph));
            if (result.glyph != 0)
            {
                VERIFY_SUCCEEDED(face->GetDesignGlyphMetrics(&result.glyph, 1, &result.metrics, FALSE));
            }
            DWRITE_FONT_METRICS fontMetrics = {};
            face->GetMetrics(&fontMetrics);
            VERIFY_IS_GREATER_THAN(fontMetrics.designUnitsPerEm, static_cast<UINT16>(0));
            result.designUnitsPerEm = fontMetrics.designUnitsPerEm;
            return result;
        }

        // Right side bearing, in pixels at 'fontSize', of the glyph for 'ch' in the test Segoe UI font (the font the test
        // system font collection uses for "Segoe UI").
        float RightSideBearing(wchar_t ch, float fontSize)
        {
            const GlyphDesignMetrics glyph = ReadGlyphDesignMetrics(L"segoeui.ttf", ch);
            VERIFY_ARE_NOT_EQUAL(static_cast<UINT16>(0), glyph.glyph, L"The test Segoe UI font has the glyph");
            return static_cast<float>(glyph.metrics.rightSideBearing) * fontSize / glyph.designUnitsPerEm;
        }

        // First and last pixel column of 'element' that contains ink (alpha above half; with 'redInkOnly', only clearly red
        // pixels), rendered with RenderTargetBitmap at scale 1; first > last when nothing is drawn.
        struct InkRange
        {
            int first;
            int last;
            int width;
        };

        InkRange RenderedInkColumns(xaml::UIElement^ element, bool redInkOnly = false)
        {
            struct State
            {
                wf::AsyncStatus renderStatus = wf::AsyncStatus::Started;
                wf::AsyncStatus pixelsStatus = wf::AsyncStatus::Started;
                ::Windows::Storage::Streams::IBuffer^ pixels = nullptr;
            };
            auto state = std::make_shared<State>();
            auto rendered = std::make_shared<Event>();
            auto pixelsRead = std::make_shared<Event>();
            xaml_media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
            RunOnUIThread([&]()
            {
                bitmap = ref new xaml_media::Imaging::RenderTargetBitmap();
                bitmap->RenderAsync(element)->Completed = ref new wf::AsyncActionCompletedHandler(
                    [state, rendered](wf::IAsyncAction^, wf::AsyncStatus status)
                {
                    state->renderStatus = status;
                    rendered->Set();
                });
            });
            rendered->WaitForDefault();
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, state->renderStatus, L"RenderAsync completed");

            int width = 0, height = 0;
            RunOnUIThread([&]()
            {
                width = bitmap->PixelWidth;
                height = bitmap->PixelHeight;
                bitmap->GetPixelsAsync()->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                    [state, pixelsRead](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, wf::AsyncStatus status)
                {
                    state->pixelsStatus = status;
                    if (status == wf::AsyncStatus::Completed)
                    {
                        state->pixels = operation->GetResults();
                    }
                    pixelsRead->Set();
                });
            });
            pixelsRead->WaitForDefault();
            VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, state->pixelsStatus, L"GetPixelsAsync completed");
            VERIFY_IS_NOT_NULL(state->pixels);
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(width * height * 4), state->pixels->Length, L"BGRA8 pixels");

            auto bytes = ref new Platform::Array<unsigned char>(state->pixels->Length);
            ::Windows::Storage::Streams::DataReader::FromBuffer(state->pixels)->ReadBytes(bytes);
            InkRange range{ width, -1, width };
            for (int x = 0; x < width; x++)
            {
                for (int y = 0; y < height; y++)
                {
                    const unsigned char* pixel = bytes->Data + (y * width + x) * 4; // BGRA
                    if (pixel[3] > 128 && (!redInkOnly || (pixel[2] > 128 && pixel[1] < 96 && pixel[0] < 96)))
                    {
                        range.first = (std::min)(range.first, x);
                        range.last = (std::max)(range.last, x);
                        break;
                    }
                }
            }
            return range;
        }
    }

    bool TextLayoutCallbacksIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextLayoutCallbacksIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextLayoutCallbacksIntegrationTests::VerifyTabCharacterAdvancesToDefaultIncrementalTabStop()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ size20 = nullptr;
        xaml_controls::RichTextBlock^ size10 = nullptr;
        xaml_docs::Run^ oneChar = nullptr;
        xaml_docs::Run^ sevenChars = nullptr;
        xaml_docs::Run^ eightChars = nullptr;
        xaml_docs::Run^ twoTabs = nullptr;
        xaml_docs::Run^ largeRun = nullptr;
        xaml_docs::Run^ smallFont = nullptr;

        RunOnUIThread([&]()
        {
            // Consolas at 20 px advances 11 px per character; the default tab stops are every 4 x 20 = 80 px.
            size20 = CreateRichTextBlock(650, 20, L"Consolas");
            size20->TextWrapping = xaml::TextWrapping::NoWrap;
            oneChar = AppendParagraphWithRun(size20, L"a\tb");
            sevenChars = AppendParagraphWithRun(size20, L"aaaaaaa\tb");   // 77 px: the next stop is 80
            eightChars = AppendParagraphWithRun(size20, L"aaaaaaaa\tb");  // 88 px: the next stop is 160
            twoTabs = AppendParagraphWithRun(size20, L"\t\tb");
            // The stops come from the paragraph font size, not from the run: a 40 px 'a' (22 px) still stops at 80.
            largeRun = AppendParagraphWithRun(size20, L"a\tb");
            largeRun->FontSize = 40;

            size10 = CreateRichTextBlock(650, 10, L"Consolas");
            size10->TextWrapping = xaml::TextWrapping::NoWrap;
            smallFont = AppendParagraphWithRun(size10, L"a\tb");

            root = CreateTopLeftPanel();
            root->Children->Append(size20);
            root->Children->Append(size10);
        });
        LoadContent(root);

        RunOnUIThread([&]()
        {
            const float charWidth = AdvanceTo(sevenChars, 1);
            LOG_OUTPUT(L"Consolas 20 advance: %f", charWidth);
            VerifyAreClose(11.0f, charWidth, L"Consolas 20 px advance");
            VerifyAreClose(77.0f, AdvanceTo(sevenChars, 7), L"Seven characters end before the first stop");

            VerifyAreClose(80.0f, AdvanceTo(oneChar, 2), L"'b' after one character and a tab");
            VerifyAreClose(80.0f, AdvanceTo(sevenChars, 8), L"'b' after seven characters and a tab");
            VerifyAreClose(160.0f, AdvanceTo(eightChars, 9), L"'b' after eight characters and a tab");
            VerifyAreClose(80.0f, AdvanceTo(twoTabs, 1), L"First of two tabs");
            VerifyAreClose(160.0f, AdvanceTo(twoTabs, 2), L"'b' after two tabs");
            VerifyAreClose(80.0f, AdvanceTo(largeRun, 2), L"'b' after a 40 px character and a tab");
            VerifyAreClose(40.0f, AdvanceTo(smallFont, 2), L"'b' after a tab at paragraph font size 10");
        });
    }

    void TextLayoutCallbacksIntegrationTests::VerifyCharacterSpacingClampAndZeroWidthSpace()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_docs::Run^ plain = nullptr;
        xaml_docs::Run^ withZeroWidthSpace = nullptr;
        xaml_docs::Run^ narrow = nullptr;
        xaml_docs::Run^ compressed = nullptr;
        xaml_docs::Run^ consolasPlain = nullptr;
        xaml_docs::Run^ consolasWithZeroWidthSpace = nullptr;

        // Unlike Segoe UI, the test Consolas font maps U+200B to a glyph with a non-zero advance, so in Consolas only
        // the text layout itself can give the zero width space no width.
        const GlyphDesignMetrics consolasZeroWidthSpace = ReadGlyphDesignMetrics(L"consola.ttf", L'\u200B');
        VERIFY_ARE_NOT_EQUAL(static_cast<UINT16>(0), consolasZeroWidthSpace.glyph, L"The test Consolas font maps U+200B to a glyph");
        const float consolasZeroWidthSpaceAdvance = static_cast<float>(consolasZeroWidthSpace.metrics.advanceWidth) * 20.0f / consolasZeroWidthSpace.designUnitsPerEm;
        LOG_OUTPUT(L"Design advance of the Consolas U+200B glyph at 20 px: %f", consolasZeroWidthSpaceAdvance);
        VERIFY_IS_GREATER_THAN(consolasZeroWidthSpaceAdvance, 5.0f, L"The Consolas U+200B glyph has a non-zero advance");

        RunOnUIThread([&]()
        {
            richTextBlock = CreateRichTextBlock(650, 20, L"Segoe UI");
            richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
            plain = AppendParagraphWithRun(richTextBlock, L"ab");
            withZeroWidthSpace = AppendParagraphWithRun(richTextBlock, L"a\u200Bb");
            narrow = AppendParagraphWithRun(richTextBlock, L"iiii");
            // -2000 thousandths of an em (-40 px) is far more than the width of an 'i'.
            compressed = AppendParagraphWithRun(richTextBlock, L"iiii");
            compressed->CharacterSpacing = -2000;
            consolasPlain = AppendParagraphWithRun(richTextBlock, L"ab");
            consolasPlain->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            consolasWithZeroWidthSpace = AppendParagraphWithRun(richTextBlock, L"a\u200Bb");
            consolasWithZeroWidthSpace->FontFamily = ref new xaml_media::FontFamily(L"Consolas");

            root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
        });
        LoadContent(root);

        RunOnUIThread([&]()
        {
            const float a = AdvanceTo(plain, 1);
            const float ab = AdvanceTo(plain, 2);
            LOG_OUTPUT(L"'a' %f, 'ab' %f, with ZWSP: %f %f %f", a, ab, AdvanceTo(withZeroWidthSpace, 1), AdvanceTo(withZeroWidthSpace, 2), AdvanceTo(withZeroWidthSpace, 3));
            VERIFY_IS_GREATER_THAN(a, 1.0f);
            VerifyAreClose(a, AdvanceTo(withZeroWidthSpace, 1), L"Caret after 'a'");
            VerifyAreClose(a, AdvanceTo(withZeroWidthSpace, 2), L"The zero width space adds no width");
            VerifyAreClose(ab, AdvanceTo(withZeroWidthSpace, 3), L"'b' ends where it ends without the zero width space");

            const float i = AdvanceTo(narrow, 1);
            VERIFY_IS_GREATER_THAN(i, 1.0f);
            float previous = 0.0f;
            for (int k = 1; k <= 4; k++)
            {
                const float x = AdvanceTo(compressed, k);
                LOG_OUTPUT(L"Compressed caret %d at %f (uncompressed %f)", k, x, AdvanceTo(narrow, k));
                VERIFY_IS_TRUE(x >= previous - c_layoutTolerance, L"A character never starts before the previous one");
                VERIFY_IS_TRUE(x <= AdvanceTo(narrow, k) + c_layoutTolerance, L"Negative spacing never widens the text");
                previous = x;
            }
            VERIFY_IS_LESS_THAN(AdvanceTo(compressed, 4), AdvanceTo(narrow, 4) - 1.0f, L"The negative spacing narrows the text");

            const float consolasA = AdvanceTo(consolasPlain, 1);
            const float consolasAB = AdvanceTo(consolasPlain, 2);
            LOG_OUTPUT(L"Consolas 'a' %f, 'ab' %f, with ZWSP: %f %f %f", consolasA, consolasAB,
                AdvanceTo(consolasWithZeroWidthSpace, 1), AdvanceTo(consolasWithZeroWidthSpace, 2), AdvanceTo(consolasWithZeroWidthSpace, 3));
            const GlyphDesignMetrics consolasLetterA = ReadGlyphDesignMetrics(L"consola.ttf", L'a');
            VerifyAreClose(static_cast<float>(consolasLetterA.metrics.advanceWidth) * 20.0f / consolasLetterA.designUnitsPerEm, consolasA,
                L"Precondition: the text is laid out in the test Consolas font");
            VerifyAreClose(consolasA, AdvanceTo(consolasWithZeroWidthSpace, 2), L"Consolas: the zero width space adds no width");
            VerifyAreClose(consolasAB, AdvanceTo(consolasWithZeroWidthSpace, 3), L"Consolas: 'b' ends where it ends without the zero width space");
        });
    }

    void TextLayoutCallbacksIntegrationTests::VerifyTrimmingWithoutLayoutRoundingAndRightToLeftClip()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ reference = nullptr;
        xaml_docs::Run^ referenceRun = nullptr;
        xaml_controls::RichTextBlock^ hebrewReference = nullptr;
        xaml_docs::Run^ hebrewRun = nullptr;

        auto createUnrounded = [](double width, Platform::String^ text)
        {
            auto block = CreateRichTextBlock(width, 20, L"Segoe UI");
            block->UseLayoutRounding = false;
            block->TextWrapping = xaml::TextWrapping::NoWrap;
            block->TextTrimming = xaml::TextTrimming::CharacterEllipsis;
            AppendParagraphWithRun(block, text);
            return block;
        };

        RunOnUIThread([&]()
        {
            reference = CreateRichTextBlock(750, 20, L"Segoe UI");
            reference->UseLayoutRounding = false;
            reference->TextWrapping = xaml::TextWrapping::NoWrap;
            referenceRun = AppendParagraphWithRun(reference, L"abcdefghijklmnop");
            hebrewReference = CreateRichTextBlock(750, 20, L"Segoe UI");
            hebrewReference->UseLayoutRounding = false;
            hebrewReference->TextWrapping = xaml::TextWrapping::NoWrap;
            hebrewRun = AppendParagraphWithRun(hebrewReference, ref new Platform::String(c_hebrewText));
            root = CreateTopLeftPanel();
            root->Children->Append(reference);
            root->Children->Append(hebrewReference);
        });
        LoadContent(root);

        float textWidth = 0, hebrewWidth = 0;
        RunOnUIThread([&]()
        {
            textWidth = AdvanceTo(referenceRun, 16);
            const Extent hebrew = RunExtent(hebrewReference, hebrewReference, hebrewRun);
            hebrewWidth = hebrew.right - hebrew.left;
        });
        LOG_OUTPUT(L"Text width %f, Hebrew width %f", textWidth, hebrewWidth);
        VERIFY_IS_GREATER_THAN(textWidth, 100.0f);
        VERIFY_IS_GREATER_THAN(hebrewWidth, 40.0f);

        xaml_controls::RichTextBlock^ fits = nullptr;
        xaml_controls::RichTextBlock^ slightlyNarrower = nullptr;
        xaml_controls::RichTextBlock^ hebrewFits = nullptr;
        xaml_controls::RichTextBlock^ hebrewNarrower = nullptr;
        xaml_controls::RichTextBlock^ roundedFits = nullptr;
        xaml_controls::RichTextBlock^ unroundedAtRoundedWidth = nullptr;
        xaml_controls::RichTextBlock^ clipLeftToRight = nullptr;
        xaml_docs::Run^ clippedRun = nullptr;
        xaml_controls::RichTextBlock^ clipRightToLeft = nullptr;
        // The rounding case needs a text width whose fraction rounds down.
        const float roundedWidth = std::floor(textWidth + 0.5f);
        const float fraction = textWidth - std::floor(textWidth);
        LOG_OUTPUT(L"Layout-rounded text width %f (fraction %f)", roundedWidth, fraction);
        VERIFY_IS_TRUE(fraction > 0.05f && fraction < 0.45f, L"The text width is a fraction above a whole pixel");
        RunOnUIThread([&]()
        {
            // Without layout rounding there is no rounding tolerance: one pixel more than the text needs keeps it whole
            // and one pixel less trims it, in both directions.
            fits = createUnrounded(textWidth + 1.0f, L"abcdefghijklmnop");
            slightlyNarrower = createUnrounded(textWidth - 1.0f, L"abcdefghijklmnop");
            hebrewFits = createUnrounded(hebrewWidth + 1.0f, ref new Platform::String(c_hebrewText));
            hebrewFits->FlowDirection = xaml::FlowDirection::RightToLeft;
            hebrewNarrower = createUnrounded(hebrewWidth - 1.0f, ref new Platform::String(c_hebrewText));
            hebrewNarrower->FlowDirection = xaml::FlowDirection::RightToLeft;
            // With layout rounding, a width equal to the layout-rounded text width (a fraction of a pixel less than the
            // text) still fits; the same width without layout rounding trims.
            roundedFits = createUnrounded(roundedWidth, L"abcdefghijklmnop");
            roundedFits->UseLayoutRounding = true;
            unroundedAtRoundedWidth = createUnrounded(roundedWidth, L"abcdefghijklmnop");
            // TextTrimming=Clip with a 40 px right padding: the text is clipped at the edge of the 40 px content area. The
            // left-to-right line has two differently formatted runs, so the run cut by the clip edge does not start the line.
            clipLeftToRight = createUnrounded(80, L"ab");
            clipLeftToRight->TextTrimming = xaml::TextTrimming::Clip;
            clipLeftToRight->Padding = xaml::ThicknessHelper::FromLengths(0, 0, 40, 0);
            clippedRun = ref new xaml_docs::Run();
            clippedRun->Text = L"cdefghijklmnop";
            clippedRun->FontWeight = Microsoft::UI::Text::FontWeights::Bold;
            safe_cast<xaml_docs::Paragraph^>(clipLeftToRight->Blocks->GetAt(0))->Inlines->Append(clippedRun);
            clipRightToLeft = createUnrounded(80, ref new Platform::String(c_hebrewText));
            clipRightToLeft->TextTrimming = xaml::TextTrimming::Clip;
            clipRightToLeft->FlowDirection = xaml::FlowDirection::RightToLeft;
            clipRightToLeft->Padding = xaml::ThicknessHelper::FromLengths(0, 0, 40, 0);
            root->Children->Append(fits);
            root->Children->Append(slightlyNarrower);
            root->Children->Append(hebrewFits);
            root->Children->Append(hebrewNarrower);
            root->Children->Append(roundedFits);
            root->Children->Append(unroundedAtRoundedWidth);
            root->Children->Append(clipLeftToRight);
            root->Children->Append(clipRightToLeft);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"IsTextTrimmed: fits %d, narrower %d, Hebrew fits %d, Hebrew narrower %d, rounded %d, unrounded at the rounded width %d, clip %d %d",
                fits->IsTextTrimmed, slightlyNarrower->IsTextTrimmed, hebrewFits->IsTextTrimmed, hebrewNarrower->IsTextTrimmed,
                roundedFits->IsTextTrimmed, unroundedAtRoundedWidth->IsTextTrimmed, clipLeftToRight->IsTextTrimmed, clipRightToLeft->IsTextTrimmed);
            VERIFY_IS_FALSE(fits->IsTextTrimmed);
            VERIFY_IS_TRUE(slightlyNarrower->IsTextTrimmed);
            VERIFY_IS_FALSE(hebrewFits->IsTextTrimmed);
            VERIFY_IS_TRUE(hebrewNarrower->IsTextTrimmed);
            VERIFY_IS_FALSE(reference->IsTextTrimmed);
            VERIFY_IS_FALSE(roundedFits->IsTextTrimmed, L"With layout rounding a sub-pixel overhang is not trimmed");
            VERIFY_IS_TRUE(unroundedAtRoundedWidth->IsTextTrimmed, L"Without layout rounding the same width trims");
            VERIFY_IS_TRUE(clipLeftToRight->IsTextTrimmed, L"Clipped left-to-right text is reported as trimmed");
            VERIFY_IS_TRUE(clipRightToLeft->IsTextTrimmed, L"Clipped right-to-left text is reported as trimmed");
            const float clippedRunStart = CharacterRect(clippedRun->ContentStart, 0, xaml_docs::LogicalDirection::Forward).X;
            LOG_OUTPUT(L"The clipped left-to-right run starts at %f", clippedRunStart);
            VERIFY_IS_TRUE(clippedRunStart > 10.0f && clippedRunStart < 30.0f, L"The clipped run starts inside the content area, after the first run");
        });

        // Left-to-right text starts at the left edge and is cut at the right edge of the content area (x = 40); the
        // right-to-left element is mirrored, so its padding is on the left and its text is cut at x = 40 from the right.
        const InkRange leftToRight = RenderedInkColumns(clipLeftToRight);
        const InkRange rightToLeft = RenderedInkColumns(clipRightToLeft);
        LOG_OUTPUT(L"Clipped ink columns: left-to-right %d..%d of %d, right-to-left %d..%d of %d",
            leftToRight.first, leftToRight.last, leftToRight.width, rightToLeft.first, rightToLeft.last, rightToLeft.width);
        VERIFY_ARE_EQUAL(80, leftToRight.width);
        VERIFY_ARE_EQUAL(80, rightToLeft.width);
        VERIFY_IS_LESS_THAN(leftToRight.first, 5, L"Left-to-right ink starts at the left edge");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(leftToRight.last, 35, L"Left-to-right ink reaches the clip edge");
        VERIFY_IS_LESS_THAN_OR_EQUAL(leftToRight.last, 40, L"No left-to-right ink in the padding");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(rightToLeft.first, 39, L"No right-to-left ink in the padding");
        VERIFY_IS_LESS_THAN_OR_EQUAL(rightToLeft.first, 44, L"Right-to-left ink reaches the clip edge");
        VERIFY_IS_GREATER_THAN(rightToLeft.last, 75, L"Right-to-left ink starts at the right edge");
    }

    void TextLayoutCallbacksIntegrationTests::VerifyTrimSideBearingsInRightToLeftParagraph()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 600), 1.0f);

        // Each text in a right-to-left RichTextBlock, once with and once without side bearing trimming.
        // Segoe UI: H, j and the Hebrew letter he have a positive right side bearing, f has none.
        const wchar_t* texts[] = { L"HHH", L"jjj", L"fff", L"\u05D4\u05D4\u05D4" };
        const bool positiveBearing[] = { true, true, false, true };
        const int count = ARRAYSIZE(texts);
        xaml_controls::StackPanel^ root = nullptr;
        std::vector<xaml_controls::RichTextBlock^> untrimmed;
        std::vector<xaml_controls::RichTextBlock^> trimmed;
        std::vector<xaml_docs::Run^> untrimmedRuns;
        std::vector<xaml_docs::Run^> trimmedRuns;

        RunOnUIThread([&]()
        {
            root = CreateTopLeftPanel();
            for (int i = 0; i < count; i++)
            {
                for (int trim = 0; trim < 2; trim++)
                {
                    auto block = CreateRichTextBlock(300, 40, L"Segoe UI");
                    block->FlowDirection = xaml::FlowDirection::RightToLeft;
                    block->OpticalMarginAlignment = trim ? xaml::OpticalMarginAlignment::TrimSideBearings : xaml::OpticalMarginAlignment::None;
                    auto run = AppendParagraphWithRun(block, ref new Platform::String(texts[i]));
                    root->Children->Append(block);
                    (trim ? trimmed : untrimmed).push_back(block);
                    (trim ? trimmedRuns : untrimmedRuns).push_back(run);
                }
            }
        });
        LoadContent(root);

        RunOnUIThread([&]()
        {
            for (int i = 0; i < count; i++)
            {
                const Extent before = RunExtent(untrimmed[i], root, untrimmedRuns[i]);
                const Extent after = RunExtent(trimmed[i], root, trimmedRuns[i]);
                LOG_OUTPUT(L"Text %d: untrimmed %f..%f, trimmed %f..%f", i, before.left, before.right, after.left, after.right);
                // Same text, same width: trimming only moves the line, it does not change its length.
                VerifyAreClose(before.right - before.left, after.right - after.left, L"Trimming keeps the line width");
                const float shift = after.right - before.right;
                // The line starts at the right edge: it moves right by the right side bearing of the edge glyph, taken from
                // the font's design metrics; a glyph without a positive side bearing is not moved.
                const float rightSideBearing = RightSideBearing(texts[i][0], 40.0f);
                const float expectedShift = (std::max)(0.0f, rightSideBearing);
                LOG_OUTPUT(L"Text %d: shift %f, right side bearing %f", i, shift, rightSideBearing);
                VERIFY_ARE_EQUAL(positiveBearing[i], rightSideBearing > 0.5f, texts[i]);
                VerifyAreClose(expectedShift, shift, texts[i], 0.1f);
            }
        });
    }

    void TextLayoutCallbacksIntegrationTests::VerifyDetectFromContentAlignsToDetectedReadingDirection()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 600), 1.0f);

        struct Case
        {
            xaml::FlowDirection flow;
            const wchar_t* text;
            bool rightToLeftText;
            xaml_controls::RichTextBlock^ detect;
            xaml_controls::RichTextBlock^ left;
            xaml_controls::RichTextBlock^ right;
        };
        std::vector<Case> cases = {
            { xaml::FlowDirection::LeftToRight, L"abc def", false },
            { xaml::FlowDirection::LeftToRight, c_hebrewText, true },
            { xaml::FlowDirection::RightToLeft, L"abc def", false },
            { xaml::FlowDirection::RightToLeft, c_hebrewText, true },
        };

        xaml_controls::StackPanel^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = CreateTopLeftPanel();
            auto create = [&](const Case& c, xaml::TextAlignment alignment)
            {
                auto block = CreateRichTextBlock(300, 20, L"Segoe UI");
                block->FlowDirection = c.flow;
                block->TextAlignment = alignment;
                // The paragraph direction comes from FlowDirection; only the alignment follows the content.
                block->TextReadingOrder = xaml::TextReadingOrder::UseFlowDirection;
                AppendParagraphWithRun(block, ref new Platform::String(c.text));
                root->Children->Append(block);
                return block;
            };
            for (auto& c : cases)
            {
                c.detect = create(c, xaml::TextAlignment::DetectFromContent);
                c.left = create(c, xaml::TextAlignment::Left);
                c.right = create(c, xaml::TextAlignment::Right);
            }
        });
        LoadContent(root);

        for (const auto& c : cases)
        {
            // References: the same paragraph aligned to each side (which alignment value is which visual side depends on
            // FlowDirection, so take the reference whose ink is on the side of the detected reading direction's start).
            const InkRange detect = RenderedInkColumns(c.detect);
            const InkRange first = RenderedInkColumns(c.left);
            const InkRange second = RenderedInkColumns(c.right);
            const InkRange& visualLeft = (first.first < second.first) ? first : second;
            const InkRange& visualRight = (first.first < second.first) ? second : first;
            LOG_OUTPUT(L"FlowDirection %d, %s text: DetectFromContent ink %d..%d, visual left %d..%d, visual right %d..%d",
                static_cast<int>(c.flow), c.rightToLeftText ? L"Hebrew" : L"Latin", detect.first, detect.last,
                visualLeft.first, visualLeft.last, visualRight.first, visualRight.last);
            VERIFY_IS_LESS_THAN_OR_EQUAL(visualLeft.first, 5, L"Precondition: one reference starts at the left edge");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(visualRight.last, 294, L"Precondition: the other reference ends at the right edge");
            VERIFY_IS_GREATER_THAN(visualRight.first - visualLeft.first, 50, L"Precondition: the references are far apart");

            // The paragraph starts at the left edge for left-to-right text and at the right edge for right-to-left text,
            // whatever the element's FlowDirection.
            const InkRange& expected = c.rightToLeftText ? visualRight : visualLeft;
            VERIFY_IS_TRUE(std::abs(detect.first - expected.first) <= 1 && std::abs(detect.last - expected.last) <= 1,
                c.rightToLeftText ? L"Right-to-left text is aligned to the right edge" : L"Left-to-right text is aligned to the left edge");
        }
    }

    void TextLayoutCallbacksIntegrationTests::VerifyDigitsFollowNativeDigitSubstitutionOfRunLanguage()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        // Bengali (Bangladesh) uses native digit substitution with Bengali digits in the system locale data.
        int digitSubstitution = -1;
        const int read = ::GetLocaleInfoEx(L"bn-BD", LOCALE_IDIGITSUBSTITUTION | LOCALE_RETURN_NUMBER,
            reinterpret_cast<LPWSTR>(&digitSubstitution), sizeof(digitSubstitution) / sizeof(wchar_t));
        wchar_t nativeDigits[11] = {};
        ::GetLocaleInfoEx(L"bn-BD", LOCALE_SNATIVEDIGITS, nativeDigits, ARRAYSIZE(nativeDigits));
        LOG_OUTPUT(L"bn-BD digit substitution %d, native zero U+%04X", digitSubstitution, static_cast<unsigned int>(nativeDigits[0]));
        if (read == 0 || digitSubstitution != 2 || nativeDigits[0] != L'\u09E6')
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"bn-BD does not use native Bengali digits on this machine.");
            return;
        }

        xaml_controls::StackPanel^ root = nullptr;
        xaml_docs::Run^ western = nullptr;
        xaml_docs::Run^ bengaliLanguage = nullptr;
        xaml_docs::Run^ bengaliDigits = nullptr;
        RunOnUIThread([&]()
        {
            auto richTextBlock = CreateRichTextBlock(650, 20, L"Segoe UI");
            richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
            western = AppendParagraphWithRun(richTextBlock, L"1234%");
            western->Language = L"en-US";
            bengaliLanguage = AppendParagraphWithRun(richTextBlock, L"1234%");
            bengaliLanguage->Language = L"bn-BD";
            bengaliDigits = AppendParagraphWithRun(richTextBlock, L"\u09E7\u09E8\u09E9\u09EA%");
            bengaliDigits->Language = L"en-US";
            root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
        });
        LoadContent(root);

        RunOnUIThread([&]()
        {
            for (int k = 1; k <= 5; k++)
            {
                LOG_OUTPUT(L"caret %d: en-US digits %f, bn-BD digits %f, Bengali digits %f", k,
                    AdvanceTo(western, k), AdvanceTo(bengaliLanguage, k), AdvanceTo(bengaliDigits, k));
            }
            VERIFY_IS_GREATER_THAN(std::abs(AdvanceTo(western, 4) - AdvanceTo(bengaliDigits, 4)), 1.0f, L"Precondition: Western and Bengali digits have different widths");
            // The digits of the bn-BD run are laid out as the Bengali digits; the percent sign stays the Western one.
            for (int k = 1; k <= 5; k++)
            {
                VerifyAreClose(AdvanceTo(bengaliDigits, k), AdvanceTo(bengaliLanguage, k), L"bn-BD digits are laid out as Bengali digits");
            }
        });
    }

    void TextLayoutCallbacksIntegrationTests::VerifyPositiveCharacterSpacingAfterReverseDirectionRun()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_docs::Run^ latinOnly = nullptr;
        xaml_docs::Run^ latinOnlySpaced = nullptr;
        xaml_docs::Run^ hebrew = nullptr;
        xaml_docs::Run^ latinAfterHebrew = nullptr;
        xaml_docs::Run^ hebrewSpaced = nullptr;
        xaml_docs::Run^ latinAfterHebrewSpaced = nullptr;
        xaml_docs::Run^ adjacentHebrew = nullptr;
        xaml_docs::Run^ latinAdjacentToHebrew = nullptr;
        xaml_docs::Run^ adjacentHebrewSpaced = nullptr;
        xaml_docs::Run^ latinAdjacentToHebrewSpaced = nullptr;
        xaml_controls::RichTextBlock^ adjacentBlock = nullptr;
        xaml_controls::RichTextBlock^ adjacentSpacedBlock = nullptr;

        RunOnUIThread([&]()
        {
            richTextBlock = CreateRichTextBlock(650, 20, L"Consolas");
            richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
            latinOnly = AppendParagraphWithRun(richTextBlock, L"abcd");
            latinOnlySpaced = AppendParagraphWithRun(richTextBlock, L"abcd");
            latinOnlySpaced->CharacterSpacing = 500;

            auto appendMixed = [&](xaml_controls::RichTextBlock^ target, int spacing, const wchar_t* rtlText, xaml_docs::Run^& rtl, xaml_docs::Run^& ltr)
            {
                auto paragraph = ref new xaml_docs::Paragraph();
                paragraph->CharacterSpacing = spacing;
                rtl = ref new xaml_docs::Run();
                rtl->Text = ref new Platform::String(rtlText);
                ltr = ref new xaml_docs::Run();
                ltr->Text = L"abcd";
                paragraph->Inlines->Append(rtl);
                paragraph->Inlines->Append(ltr);
                target->Blocks->Append(paragraph);
            };
            appendMixed(richTextBlock, 0, L"\u05D0\u05D1 ", hebrew, latinAfterHebrew);
            appendMixed(richTextBlock, 500, L"\u05D0\u05D1 ", hebrewSpaced, latinAfterHebrewSpaced);

            // The Latin run directly follows the last Hebrew letter (no space in between). The paragraph direction is
            // left-to-right (not detected from the leading Hebrew letters), so the Hebrew run is the reverse-direction run.
            // Each in a block of its own, with the Latin run in red, so that the drawn Latin glyphs can be found.
            auto createAdjacentBlock = [&]()
            {
                auto block = CreateRichTextBlock(650, 20, L"Consolas");
                block->TextWrapping = xaml::TextWrapping::NoWrap;
                block->FlowDirection = xaml::FlowDirection::LeftToRight;
                block->TextReadingOrder = xaml::TextReadingOrder::UseFlowDirection;
                return block;
            };
            adjacentBlock = createAdjacentBlock();
            adjacentSpacedBlock = createAdjacentBlock();
            appendMixed(adjacentBlock, 0, L"\u05D0\u05D1", adjacentHebrew, latinAdjacentToHebrew);
            appendMixed(adjacentSpacedBlock, 500, L"\u05D0\u05D1", adjacentHebrewSpaced, latinAdjacentToHebrewSpaced);
            latinAdjacentToHebrew->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            latinAdjacentToHebrewSpaced->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);

            root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(adjacentBlock);
            root->Children->Append(adjacentSpacedBlock);
        });
        LoadContent(root);

        RunOnUIThread([&]()
        {
            for (int k = 0; k <= 4; k++)
            {
                LOG_OUTPUT(L"caret %d: latin %f spaced %f | after Hebrew %f spaced %f", k,
                    AdvanceTo(latinOnly, k), AdvanceTo(latinOnlySpaced, k), AdvanceTo(latinAfterHebrew, k), AdvanceTo(latinAfterHebrewSpaced, k));
            }
            // 500 thousandths of an em at 20 px is 10 px after each character.
            const float extraPerCharacter = AdvanceTo(latinOnlySpaced, 1) - AdvanceTo(latinOnly, 1);
            VerifyAreClose(10.0f, extraPerCharacter, L"Spacing after one character of an all left-to-right line");
            for (int k = 1; k <= 3; k++)
            {
                VerifyAreClose(AdvanceTo(latinAfterHebrew, k) + 10.0f * k, AdvanceTo(latinAfterHebrewSpaced, k), L"Spacing after the reverse run");
            }

            // Line-relative caret positions in the Latin run that directly follows the Hebrew run: with the spacing, each of
            // the two Hebrew letters and each Latin letter before caret k is followed by 10 px, so the caret after Latin
            // letter k (k = 1..3, not the last letter of the line) moves by 10 px * (2 + k).
            for (int k = 1; k <= 3; k++)
            {
                const float unspaced = CharacterRect(latinAdjacentToHebrew->ContentStart, k, xaml_docs::LogicalDirection::Forward).X;
                const float spaced = CharacterRect(latinAdjacentToHebrewSpaced->ContentStart, k, xaml_docs::LogicalDirection::Forward).X;
                LOG_OUTPUT(L"Latin caret %d after the adjacent Hebrew run: unspaced %f, spaced %f", k, unspaced, spaced);
                VerifyAreClose(unspaced + 10.0f * (2 + k), spaced, L"Spacing of every character before the caret, including the last Hebrew letter");
            }
        });

        // The drawn Latin glyphs move with their carets: the first one is drawn after the spacing of both Hebrew letters,
        // 20 px to the right of where it is drawn without spacing.
        const InkRange latinInk = RenderedInkColumns(adjacentBlock, true);
        const InkRange latinSpacedInk = RenderedInkColumns(adjacentSpacedBlock, true);
        LOG_OUTPUT(L"Red Latin ink: unspaced %d..%d, spaced %d..%d", latinInk.first, latinInk.last, latinSpacedInk.first, latinSpacedInk.last);
        VERIFY_IS_LESS_THAN_OR_EQUAL(latinInk.first, latinInk.last, L"The unspaced Latin run is drawn");
        VERIFY_IS_LESS_THAN_OR_EQUAL(latinSpacedInk.first, latinSpacedInk.last, L"The spaced Latin run is drawn");
        VERIFY_IS_TRUE(std::abs(latinSpacedInk.first - (latinInk.first + 20)) <= 1, L"The first Latin glyph is drawn after the spacing of both Hebrew letters");
    }

    void TextLayoutCallbacksIntegrationTests::VerifyNarrowerWidthKeepsParagraphBreakPosition()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(700, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_docs::Run^ run = nullptr;

        RunOnUIThread([&]()
        {
            // 'aaaa ' (5 characters, 44 px of visible text) per line at 60 px; two 30 px lines fit in 75 px, and the
            // rest of the paragraph flows into the overflow.
            richTextBlock = CreateRichTextBlock(60, 20, L"Consolas");
            richTextBlock->TextWrapping = xaml::TextWrapping::Wrap;
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->LineHeight = 30;
            richTextBlock->Height = 75;
            run = AppendParagraphWithRun(richTextBlock, L"aaaa bbbb cccc dddd eeee");
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            overflow->Width = 300;
            richTextBlock->OverflowContentTarget = overflow;
            root = CreateTopLeftPanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
        });
        LoadContent(root);

        int start = 0, breakAt60 = 0;
        RunOnUIThread([&]()
        {
            start = run->ContentStart->Offset;
            breakAt60 = overflow->ContentStart->Offset;
            LOG_OUTPUT(L"Paragraph start %d, overflow start at 60 px %d", start, breakAt60);
            VERIFY_IS_TRUE(richTextBlock->HasOverflowContent);
            VERIFY_ARE_EQUAL(start + 10, breakAt60, L"Two 5-character lines stay in the RichTextBlock");
            // Narrower, but every line still fits: same break.
            richTextBlock->Width = 50;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Overflow start at 50 px %d", overflow->ContentStart->Offset);
            VERIFY_ARE_EQUAL(breakAt60, overflow->ContentStart->Offset, L"Lines that still fit keep the break");
            VERIFY_IS_TRUE(richTextBlock->HasOverflowContent);
            // Same width, room for one line less: the break moves up one line.
            richTextBlock->Height = 45;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Overflow start at 50 px and 45 px high %d", overflow->ContentStart->Offset);
            VERIFY_ARE_EQUAL(start + 5, overflow->ContentStart->Offset, L"A lower height keeps only the first line");
            VERIFY_IS_TRUE(richTextBlock->HasOverflowContent);
            // Below the width of 'aaaa' the lines break inside the words: the overflow starts earlier.
            richTextBlock->Width = 30;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Overflow start at 30 px %d", overflow->ContentStart->Offset);
            VERIFY_IS_GREATER_THAN(overflow->ContentStart->Offset, start, L"Part of the first word stays in the RichTextBlock");
            VERIFY_IS_LESS_THAN(overflow->ContentStart->Offset, start + 5, L"Narrowing below the width of a word moves the break into the first word");
        });
    }

    } }
} } } }
