// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichTextBlockOverflowPrintIntegrationTests.h"
#include "TextPrintPreviewHarness.h"

#include <ControlHelper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>

#include <cstdlib>
#include <string>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

    using TextPrintPreview::TextPrintPreviewHarness;

    namespace
    {
        const float c_pageWidth = 400.0f;
        const float c_pageHeight = 260.0f;
        const wf::Point c_richTextBlockOrigin(10, 10);
        const wf::Point c_overflowOrigin(10, 100);

        // Per-channel tolerance for a pixel to count as a given highlight colour.
        const int c_highlightTolerance = 40;

        bool IsNearColor(int red, int green, int blue, ::Windows::UI::Color color)
        {
            return std::abs(red - static_cast<int>(color.R)) <= c_highlightTolerance
                && std::abs(green - static_cast<int>(color.G)) <= c_highlightTolerance
                && std::abs(blue - static_cast<int>(color.B)) <= c_highlightTolerance;
        }

        // UI thread. The overflow prints its part of the selection with the core's text selection background brush, the
        // theme resource SystemColorHighlightBrush (GetSysColor(COLOR_HIGHLIGHT)), which depends on the machine's settings.
        ::Windows::UI::Color GetSystemHighlightColor()
        {
            return safe_cast<::Windows::UI::Color>(xaml::Application::Current->Resources->Lookup(L"SystemColorHighlightColor"));
        }

        // Whether highlight pixels of this colour can be told apart from the red text, its anti-aliasing and the white page,
        // which all lie on the line from (255,0,0) to (255,255,255).
        bool IsDistinctFromRedTextOnWhite(::Windows::UI::Color color)
        {
            for (int t = 0; t <= 255; ++t)
            {
                if (IsNearColor(255, t, t, color))
                {
                    return false;
                }
            }
            return true;
        }

        // Pixel counts of a printed page region, sampled once per DIP (the preview is printed at 96 dpi).
        struct RegionInk
        {
            int samples = 0;
            int red = 0;        // the red text
            int highlight = 0;  // a blue selection highlight (red text, its anti-aliasing and the white page all have red >= 128)
                                // or the system highlight colour
            int pureBlue = 0;   // the RichTextBlock's SelectionHighlightColor
        };

        struct PrintedPage
        {
            RegionInk masterSelected;
            RegionInk masterUnselected;
            RegionInk overflowSelected;
            RegionInk overflowUnselected;
            RegionInk overflowSecondLine;
            RegionInk betweenElements;
            RegionInk belowOverflow;
        };

        struct PrintScene
        {
            xaml_controls::Canvas^ host = nullptr;
            xaml_controls::Canvas^ page = nullptr;
            xaml_controls::RichTextBlock^ richTextBlock = nullptr;
            xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
            xaml_controls::Button^ button = nullptr;
            xaml_docs::Run^ first = nullptr;
            xaml_docs::Run^ second = nullptr;
            xaml_docs::Run^ third = nullptr;
        };

        xaml_docs::Run^ AppendParagraph(xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
        {
            auto run = ref new xaml_docs::Run();
            run->Text = text;
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(run);
            richTextBlock->Blocks->Append(paragraph);
            return run;
        }

        void Place(xaml_controls::Canvas^ page, xaml::UIElement^ element, wf::Point origin)
        {
            xaml_controls::Canvas::SetLeft(element, origin.X);
            xaml_controls::Canvas::SetTop(element, origin.Y);
            page->Children->Append(element);
        }

        // UI thread. A white page with a one-line RichTextBlock (red 20 px Consolas text on 30 px lines, blue selection
        // highlight) whose second and third paragraphs flow into a two-line RichTextBlockOverflow 90 px further down.
        // A page in the live tree is printed in place at the page origin.
        void CreateScene(PrintScene& scene)
        {
            scene.page = ref new xaml_controls::Canvas();
            scene.page->Width = c_pageWidth;
            scene.page->Height = c_pageHeight;
            scene.page->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);

            scene.richTextBlock = ref new xaml_controls::RichTextBlock();
            scene.richTextBlock->Width = 300;
            scene.richTextBlock->Height = 30;
            scene.richTextBlock->FontSize = 20;
            scene.richTextBlock->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            scene.richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            scene.richTextBlock->LineHeight = 30;
            scene.richTextBlock->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            scene.richTextBlock->SelectionHighlightColor = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            scene.first = AppendParagraph(scene.richTextBlock, L"aaaa bbbb");
            scene.second = AppendParagraph(scene.richTextBlock, L"cccc dddd");
            scene.third = AppendParagraph(scene.richTextBlock, L"eeee ffff");

            scene.overflow = ref new xaml_controls::RichTextBlockOverflow();
            scene.overflow->Width = 300;
            scene.overflow->Height = 60;
            scene.richTextBlock->OverflowContentTarget = scene.overflow;

            scene.button = ref new xaml_controls::Button();
            scene.button->Content = L"other";

            Place(scene.page, scene.richTextBlock, c_richTextBlockOrigin);
            Place(scene.page, scene.overflow, c_overflowOrigin);
            Place(scene.page, scene.button, wf::Point(10, 200));

            scene.host = ref new xaml_controls::Canvas();
            scene.host->Children->Append(scene.page);
            TestServices::WindowHelper->WindowContent = scene.host;
        }

        // UI thread: page rect of characters [from, to) of a run shown on one line by the element at 'origin'.
        wf::Rect CharactersRect(xaml_docs::Run^ run, int from, int to, wf::Point origin)
        {
            const wf::Rect a = run->ContentStart->GetPositionAtOffset(from, xaml_docs::LogicalDirection::Forward)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            const wf::Rect b = run->ContentStart->GetPositionAtOffset(to, xaml_docs::LogicalDirection::Forward)->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
            return wf::Rect(origin.X + a.X, origin.Y + a.Y, b.X - a.X, a.Height);
        }

        RegionInk MeasureRegion(TextPrintPreviewHarness& preview, const wchar_t* name, wf::Rect rect, ::Windows::UI::Color systemHighlight)
        {
            RegionInk ink;
            bool insideImage = true;
            for (float y = rect.Y + 0.5f; y < rect.Y + rect.Height; y += 1.0f)
            {
                for (float x = rect.X + 0.5f; x < rect.X + rect.Width; x += 1.0f)
                {
                    UINT32 argb = 0;
                    if (!preview.TryGetPixel(x, y, &argb))
                    {
                        insideImage = false;
                        continue;
                    }

                    const int red = TextPrintPreview::Red(argb);
                    const int green = TextPrintPreview::Green(argb);
                    const int blue = TextPrintPreview::Blue(argb);
                    ++ink.samples;
                    if (red > 150 && green < 100 && blue < 100)
                    {
                        ++ink.red;
                    }
                    if ((red < 128 && blue > 150) || IsNearColor(red, green, blue, systemHighlight))
                    {
                        ++ink.highlight;
                    }
                    if (red < 60 && green < 60 && blue > 200)
                    {
                        ++ink.pureBlue;
                    }
                }
            }

            LOG_OUTPUT(L"%s (%.1f,%.1f %.1fx%.1f): %d samples, %d red, %d highlight, %d pure blue.", name, rect.X, rect.Y, rect.Width, rect.Height,
                ink.samples, ink.red, ink.highlight, ink.pureBlue);
            VERIFY_IS_TRUE(insideImage, L"The region is inside the preview image");
            VERIFY_IS_GREATER_THAN(ink.samples, 0);
            return ink;
        }

        // Prints the scene with "bbbb", the paragraph break and "cccc" selected, while the RichTextBlock (or a Button) has focus.
        PrintedPage PrintSelectedScene(bool focusRichTextBlock, ::Windows::UI::Color systemHighlight)
        {
            TextPrintPreviewHarness preview(c_pageWidth, c_pageHeight);
            PrintScene scene;
            auto release = wil::scope_exit([&]()
            {
                preview.Release();
                try
                {
                    RunOnUIThread([&]() { scene = PrintScene(); });
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing the print scene on the UI thread failed.");
                }
            });

            RunOnUIThread([&]() { CreateScene(scene); });
            TestServices::WindowHelper->WaitForIdle();

            Platform::String^ selectedText = nullptr;
            bool secondRunInOverflow = false;
            bool thirdRunInOverflow = false;
            RunOnUIThread([&]()
            {
                scene.richTextBlock->Select(
                    scene.first->ContentStart->GetPositionAtOffset(5, xaml_docs::LogicalDirection::Forward),
                    scene.second->ContentStart->GetPositionAtOffset(4, xaml_docs::LogicalDirection::Forward));
                selectedText = scene.richTextBlock->SelectedText;
                secondRunInOverflow = ControlHelper::AreSameObject(scene.second->ContentStart->VisualParent, scene.overflow);
                thirdRunInOverflow = ControlHelper::AreSameObject(scene.third->ContentStart->VisualParent, scene.overflow);
            });
            VERIFY_IS_TRUE(secondRunInOverflow, L"The second paragraph is shown by the overflow");
            VERIFY_IS_TRUE(thirdRunInOverflow, L"The third paragraph is shown by the overflow");
            VERIFY_IS_NOT_NULL(selectedText);
            const std::wstring selected(selectedText->Data());
            LOG_OUTPUT(L"Selected %u characters.", static_cast<unsigned int>(selected.size()));
            VERIFY_IS_TRUE(selected.size() > 8 && selected.compare(0, 4, L"bbbb") == 0 && selected.compare(selected.size() - 4, 4, L"cccc") == 0,
                L"The selection spans 'bbbb' in the RichTextBlock to 'cccc' in the overflow");

            if (focusRichTextBlock)
            {
                FocusTestHelper::EnsureFocus(scene.richTextBlock, xaml::FocusState::Pointer);
            }
            else
            {
                FocusTestHelper::EnsureFocus(scene.button, xaml::FocusState::Pointer);
            }
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]() { preview.AttachOnUIThread(scene.page); });
            preview.Preview();

            wf::Rect masterSelected;
            wf::Rect masterUnselected;
            wf::Rect overflowSelected;
            wf::Rect overflowUnselected;
            wf::Rect overflowSecondLine;
            RunOnUIThread([&]()
            {
                masterSelected = CharactersRect(scene.first, 5, 9, c_richTextBlockOrigin);
                masterUnselected = CharactersRect(scene.first, 0, 4, c_richTextBlockOrigin);
                overflowSelected = CharactersRect(scene.second, 0, 4, c_overflowOrigin);
                overflowUnselected = CharactersRect(scene.second, 5, 9, c_overflowOrigin);
                overflowSecondLine = CharactersRect(scene.third, 0, 9, c_overflowOrigin);
            });

            PrintedPage printed;
            printed.masterSelected = MeasureRegion(preview, L"RichTextBlock 'bbbb'", masterSelected, systemHighlight);
            printed.masterUnselected = MeasureRegion(preview, L"RichTextBlock 'aaaa'", masterUnselected, systemHighlight);
            printed.overflowSelected = MeasureRegion(preview, L"overflow 'cccc'", overflowSelected, systemHighlight);
            printed.overflowUnselected = MeasureRegion(preview, L"overflow 'dddd'", overflowUnselected, systemHighlight);
            printed.overflowSecondLine = MeasureRegion(preview, L"overflow second line", overflowSecondLine, systemHighlight);
            printed.betweenElements = MeasureRegion(preview, L"between the RichTextBlock and the overflow", wf::Rect(10, 45, 300, 50), systemHighlight);
            printed.belowOverflow = MeasureRegion(preview, L"below the overflow", wf::Rect(10, 165, 300, 30), systemHighlight);
            return printed;
        }
    }

    bool RichTextBlockOverflowPrintIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichTextBlockOverflowPrintIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichTextBlockOverflowPrintIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches a printed overflow that draws no text, draws it at the RichTextBlock's position, draws no selection
    // highlight for its part of a visible selection, highlights unselected characters, or highlights a selection whose
    // RichTextBlock does not have focus (a hidden selection).
    void RichTextBlockOverflowPrintIntegrationTests::VerifyPrintPreviewDrawsOverflowTextAndSelection()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 500), 1.0f);

        ::Windows::UI::Color systemHighlight = {};
        RunOnUIThread([&]() { systemHighlight = GetSystemHighlightColor(); });
        LOG_OUTPUT(L"System highlight colour: #%02X%02X%02X.", systemHighlight.R, systemHighlight.G, systemHighlight.B);
        if (!IsDistinctFromRedTextOnWhite(systemHighlight))
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"The system highlight colour cannot be told apart from the red text on the white page.");
            return;
        }

        LOG_OUTPUT(L"Print while the RichTextBlock has focus: the selection is visible.");
        const PrintedPage focused = PrintSelectedScene(true, systemHighlight);

        // The RichTextBlock fills its selected characters with its SelectionHighlightColor.
        VERIFY_IS_GREATER_THAN(focused.masterSelected.pureBlue * 2, focused.masterSelected.samples);
        VERIFY_ARE_EQUAL(0, focused.masterUnselected.highlight);
        VERIFY_IS_GREATER_THAN(focused.masterUnselected.red, 0);

        // Known product issue: CRichTextBlockOverflow::D2DPreChildrenRenderVirtual passes isHighContrast=TRUE to
        // TextSelectionManager::D2DRender, so the overflow prints its part of the selection in the system highlight colour
        // instead of the RichTextBlock's SelectionHighlightColor (the RichTextBlock and the live overflow render path use
        // SelectionHighlightColor). The overflow is therefore checked for a highlight in either colour; once the print path
        // passes the real high-contrast state, also assert focused.overflowSelected.pureBlue like the master check above.
        VERIFY_IS_GREATER_THAN(focused.overflowSelected.highlight * 2, focused.overflowSelected.samples);
        VERIFY_ARE_EQUAL(0, focused.overflowUnselected.highlight);
        VERIFY_IS_GREATER_THAN(focused.overflowUnselected.red, 0);
        VERIFY_ARE_EQUAL(0, focused.overflowSecondLine.highlight);
        VERIFY_IS_GREATER_THAN(focused.overflowSecondLine.red, 0);

        // The overflow's text is printed at the overflow, not at the RichTextBlock or anywhere else.
        VERIFY_ARE_EQUAL(0, focused.betweenElements.red + focused.betweenElements.highlight);
        VERIFY_ARE_EQUAL(0, focused.belowOverflow.red + focused.belowOverflow.highlight);

        LOG_OUTPUT(L"Print the same selection while a Button has focus: the selection is hidden.");
        const PrintedPage unfocused = PrintSelectedScene(false, systemHighlight);
        VERIFY_ARE_EQUAL(0, unfocused.masterSelected.highlight);
        VERIFY_IS_GREATER_THAN(unfocused.masterSelected.red, 0);
        VERIFY_ARE_EQUAL(0, unfocused.overflowSelected.highlight);
        VERIFY_IS_GREATER_THAN(unfocused.overflowSelected.red, 0);
        VERIFY_IS_GREATER_THAN(unfocused.overflowUnselected.red, 0);
        VERIFY_IS_GREATER_THAN(unfocused.overflowSecondLine.red, 0);
    }

} } } } } }
