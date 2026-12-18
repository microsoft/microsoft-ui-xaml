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

        bool IsTextLayoutReleased(xaml_controls::TextBlock^ textBlock)
        {
            return TestServices::Utilities->IsTextLayoutReleased(textBlock);
        }

        // Idle TextBlock layouts are normally released after a delay. This releases them on the next frame instead,
        // so a WaitForIdle is enough to reach the released state. The returned guard restores the delay.
        auto ReleaseTextLayoutsOnNextFrame()
        {
            TestServices::Utilities->OverrideTextLayoutReleaseDelay(true);
            return wil::scope_exit([]() { TestServices::Utilities->OverrideTextLayoutReleaseDelay(false); });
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

        wf::Rect GetCharacterRect(xaml_controls::TextBlock^ textBlock, int offset)
        {
            return textBlock->ContentStart->GetPositionAtOffset(offset, xaml_docs::LogicalDirection::Forward)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
        }
    }

    void TextBlockIntegrationTests::VerifyMetricsAreStableWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        auto restoreDelay = ReleaseTextLayoutsOnNextFrame();
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;
        TextBlockMetrics retained = {};

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(200, &host);
            TestServices::WindowHelper->WindowContent = host;

            // Layout runs synchronously here; idle layouts are only released when a frame is rendered.
            textBlock->UpdateLayout();
            VERIFY_IS_FALSE(IsTextLayoutReleased(textBlock));
            retained = GetMetrics(textBlock);
            VERIFY_IS_GREATER_THAN(retained.actualHeight, 0.0);
            VERIFY_IS_GREATER_THAN(retained.baselineOffset, 0.0);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Values reported from the released state match the retained layout.
        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VerifyMetricsEqual(retained, GetMetrics(textBlock));

            // Arrange-only pass at the same width reuses the released layout's metrics.
            textBlock->InvalidateArrange();
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VerifyMetricsEqual(retained, GetMetrics(textBlock));

            // Narrower width rebuilds the layout from the released state and wraps onto more lines.
            host->Width = 100;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(textBlock->ActualHeight, retained.actualHeight);
            host->Width = 200;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VerifyMetricsEqual(retained, GetMetrics(textBlock));
        });
    }

    void TextBlockIntegrationTests::VerifyIsTextTrimmedWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        auto restoreDelay = ReleaseTextLayoutsOnNextFrame();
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

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(textBlock->IsTextTrimmed);
            host->Width = 2000;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(textBlock->IsTextTrimmed);
            host->Width = 60;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(textBlock->IsTextTrimmed);
        });
    }

    void TextBlockIntegrationTests::VerifyRightToLeftCharacterRectWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        auto restoreDelay = ReleaseTextLayoutsOnNextFrame();
        xaml_controls::TextBlock^ released = nullptr;
        xaml_controls::TextBlock^ reference = nullptr;
        xaml_controls::Border^ releasedHost = nullptr;
        xaml_controls::Border^ referenceHost = nullptr;
        const int offsets[] = { 1, 5, 12, 20, 30 };
        std::vector<wf::Rect> referenceRects;

        RunOnUIThread([&]()
        {
            Platform::String^ text = L"\x05E9\x05DC\x05D5\x05DD \x05E2\x05D5\x05DC\x05DD, abc \x05D1\x05D3\x05D9\x05E7\x05D4 \x05D0\x05E8\x05D5\x05DB\x05D4 \x05D9\x05D5\x05EA\x05E8";
            released = CreateHostedTextBlock(200, &releasedHost);
            reference = CreateHostedTextBlock(200, &referenceHost);
            auto configure = [text](xaml_controls::TextBlock^ textBlock)
            {
                textBlock->FlowDirection = xaml::FlowDirection::RightToLeft;
                textBlock->Text = text;
            };
            configure(released);
            configure(reference);

            auto panel = ref new xaml_controls::StackPanel();
            panel->Children->Append(releasedHost);
            panel->Children->Append(referenceHost);
            TestServices::WindowHelper->WindowContent = panel;

            // Hit test the reference while it still has its layout. Hit testing keeps the layout from being released,
            // so the reference stays on the retained path for the rest of the test.
            panel->UpdateLayout();
            VERIFY_IS_FALSE(IsTextLayoutReleased(reference));
            for (int offset : offsets)
            {
                referenceRects.push_back(GetCharacterRect(reference, offset));
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(released));
        VERIFY_IS_FALSE(IsTextLayoutReleased(reference));

        RunOnUIThread([&]()
        {
            VerifyMetricsEqual(GetMetrics(reference), GetMetrics(released));

            // Hit testing the released TextBlock rebuilds its layout; the results must match the retained layout.
            for (size_t i = 0; i < ARRAYSIZE(offsets); i++)
            {
                const wf::Rect rect = GetCharacterRect(released, offsets[i]);
                LOG_OUTPUT(L"RTL character rect at %d: %f,%f %fx%f", offsets[i], rect.X, rect.Y, rect.Width, rect.Height);
                VERIFY_IS_GREATER_THAN(rect.Height, 0.0f);
                VERIFY_ARE_EQUAL(referenceRects[i].X, rect.X);
                VERIFY_ARE_EQUAL(referenceRects[i].Y, rect.Y);
                VERIFY_ARE_EQUAL(referenceRects[i].Width, rect.Width);
                VERIFY_ARE_EQUAL(referenceRects[i].Height, rect.Height);
            }
            VerifyMetricsEqual(GetMetrics(reference), GetMetrics(released));
        });
    }

    void TextBlockIntegrationTests::VerifySelectionWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        auto restoreDelay = ReleaseTextLayoutsOnNextFrame();
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;
        TextBlockMetrics initial = {};

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(200, &host);
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            initial = GetMetrics(textBlock);
            textBlock->IsTextSelectionEnabled = true;
            textBlock->SelectAll();
        });
        TestServices::WindowHelper->WaitForIdle();

        // Selection needs the full layout, so it stays rebuilt.
        VERIFY_IS_FALSE(IsTextLayoutReleased(textBlock));
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(textBlock->Text, textBlock->SelectedText);
            VerifyMetricsEqual(initial, GetMetrics(textBlock));
        });
    }

    void TextBlockIntegrationTests::VerifyHighlighterWhenTextLayoutIsReleased()
    {
        TestCleanupWrapper cleanup;
        auto restoreDelay = ReleaseTextLayoutsOnNextFrame();
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::Border^ host = nullptr;
        TextBlockMetrics initial = {};

        RunOnUIThread([&]()
        {
            textBlock = CreateHostedTextBlock(200, &host);
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(IsTextLayoutReleased(textBlock));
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

        // Highlighters are drawn from the full layout, so it stays rebuilt.
        VERIFY_IS_FALSE(IsTextLayoutReleased(textBlock));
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
