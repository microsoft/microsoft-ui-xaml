// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBlockIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TextControlHelper.h>

using namespace Platform;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBlock {

    bool TextBlockIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBlockIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBlockIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBlockIntegrationTests::VerifySelectingTextWithTouchShowsSelectionFlyout()
    {
        TextControlHelper::VerifySelectingTextWithTouchShowsSelectionFlyout<xaml_controls::TextBlock>(
            [](xaml_controls::TextBlock^ textBlock)
            {
                textBlock->Text = "aaaaaaaaaa";
                textBlock->IsTextSelectionEnabled = true;
            });
    }

    namespace
    {
        struct TextBlockMetrics
        {
            double actualWidth;
            double actualHeight;
            double baselineOffset;
            wf::Size desiredSize;
        };

        TextBlockMetrics GetMetrics(xaml_controls::TextBlock^ textBlock)
        {
            return { textBlock->ActualWidth, textBlock->ActualHeight, textBlock->BaselineOffset, textBlock->DesiredSize };
        }

        void VerifyMetricsEqual(const TextBlockMetrics& expected, const TextBlockMetrics& actual)
        {
            VERIFY_ARE_EQUAL(expected.actualWidth, actual.actualWidth);
            VERIFY_ARE_EQUAL(expected.actualHeight, actual.actualHeight);
            VERIFY_ARE_EQUAL(expected.baselineOffset, actual.baselineOffset);
            VERIFY_ARE_EQUAL(expected.desiredSize.Width, actual.desiredSize.Width);
            VERIFY_ARE_EQUAL(expected.desiredSize.Height, actual.desiredSize.Height);
        }

        // A wrapping TextBlock in a fixed-width Border, so the arrange width (which drives the layout max width) is controlled.
        xaml_controls::TextBlock^ CreateHostedTextBlock(double width, xaml_controls::Border^* host)
        {
            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->Text = L"The quick brown fox jumps over the lazy dog, again and again and again.";
            textBlock->TextWrapping = xaml::TextWrapping::Wrap;
            textBlock->FontSize = 16;

            *host = ref new xaml_controls::Border();
            (*host)->Width = width;
            (*host)->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            (*host)->VerticalAlignment = xaml::VerticalAlignment::Top;
            (*host)->Child = textBlock;
            return textBlock;
        }
    }

    void TextBlockIntegrationTests::VerifyMetricsAreStableWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;
        TextBlockMetrics wide = {};

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(200, &host);
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            wide = GetMetrics(textBlock);
            VERIFY_IS_GREATER_THAN(wide.actualHeight, 0.0);
            VERIFY_IS_GREATER_THAN(wide.baselineOffset, 0.0);

            // Arrange-only pass at the same width reuses the released layout's metrics.
            textBlock->InvalidateArrange();
            textBlock->UpdateLayout();
            VerifyMetricsEqual(wide, GetMetrics(textBlock));

            // Narrower width wraps onto more lines; going back restores the original metrics.
            host->Width = 100;
            textBlock->UpdateLayout();
            VERIFY_IS_GREATER_THAN(textBlock->ActualHeight, wide.actualHeight);

            host->Width = 200;
            textBlock->UpdateLayout();
            VerifyMetricsEqual(wide, GetMetrics(textBlock));
        });
    }

    void TextBlockIntegrationTests::VerifyIsTextTrimmedWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(60, &host);
            textBlock->TextWrapping = xaml::TextWrapping::NoWrap;
            textBlock->TextTrimming = xaml::TextTrimming::CharacterEllipsis;
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(textBlock->IsTextTrimmed);

            host->Width = 2000;
            textBlock->UpdateLayout();
            VERIFY_IS_FALSE(textBlock->IsTextTrimmed);

            host->Width = 60;
            textBlock->UpdateLayout();
            VERIFY_IS_TRUE(textBlock->IsTextTrimmed);
        });
    }

    void TextBlockIntegrationTests::VerifyRightToLeftCharacterRectWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;
        TextBlockMetrics initial = {};

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(200, &host);
            textBlock->FlowDirection = xaml::FlowDirection::RightToLeft;
            textBlock->Text = L"\x05E9\x05DC\x05D5\x05DD \x05E2\x05D5\x05DC\x05DD, abc \x05D1\x05D3\x05D9\x05E7\x05D4 \x05D0\x05E8\x05D5\x05DB\x05D4 \x05D9\x05D5\x05EA\x05E8";
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            initial = GetMetrics(textBlock);

            host->Width = 120;
            textBlock->UpdateLayout();
            host->Width = 200;
            textBlock->UpdateLayout();
            VerifyMetricsEqual(initial, GetMetrics(textBlock));

            // Hit testing needs the full layout, so it is rebuilt here from the released state.
            auto rect = textBlock->ContentStart->GetPositionAtOffset(1, xaml_docs::LogicalDirection::Forward)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            LOG_OUTPUT(L"RTL character rect: %f,%f %fx%f", rect.X, rect.Y, rect.Width, rect.Height);
            VERIFY_IS_GREATER_THAN(rect.Height, 0.0f);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(rect.X, 0.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(rect.X, static_cast<float>(initial.actualWidth));
            VerifyMetricsEqual(initial, GetMetrics(textBlock));
        });
    }

    void TextBlockIntegrationTests::VerifySelectionWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;
        TextBlockMetrics initial = {};

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(200, &host);
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            initial = GetMetrics(textBlock);
            textBlock->IsTextSelectionEnabled = true;
            textBlock->SelectAll();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(textBlock->Text, textBlock->SelectedText);
            VerifyMetricsEqual(initial, GetMetrics(textBlock));
        });
    }

    void TextBlockIntegrationTests::VerifyHighlighterWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;
        TextBlockMetrics initial = {};

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(200, &host);
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            initial = GetMetrics(textBlock);

            auto highlighter = ref new xaml_docs::TextHighlighter();
            highlighter->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Yellow);
            xaml_docs::TextRange range = { 4, 5 };
            highlighter->Ranges->Append(range);
            textBlock->TextHighlighters->Append(highlighter);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyMetricsEqual(initial, GetMetrics(textBlock));
            textBlock->TextHighlighters->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyMetricsEqual(initial, GetMetrics(textBlock));
        });
    }
} } } } } } // Microsoft::UI::Xaml::Tests::Controls::TextBlock
