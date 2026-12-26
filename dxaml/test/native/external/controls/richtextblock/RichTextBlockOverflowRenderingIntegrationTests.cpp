// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichTextBlockOverflowRenderingIntegrationTests.h"
#include "RichTextBlockOverflowTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <FocusTestHelper.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    namespace
    {
        using RichTextBlockOverflowTestHelpers::AppendParagraph;
        using RichTextBlockOverflowTestHelpers::CreateOneLineRichTextBlock;
        using RichTextBlockOverflowTestHelpers::CreateRun;
        using RichTextBlockOverflowTestHelpers::CreateTopLeftPanel;
        using RichTextBlockOverflowTestHelpers::LinkOverflow;

        // A one-line RichTextBlock whose following paragraphs flow into 'overflow' (70 px high).
        xaml_controls::RichTextBlock^ CreateLinkedRichTextBlock(xaml_controls::RichTextBlockOverflow^ overflow)
        {
            auto richTextBlock = CreateOneLineRichTextBlock();
            LinkOverflow(richTextBlock, overflow, 70);
            return richTextBlock;
        }

        xaml_controls::StackPanel^ CreateWhitePanel()
        {
            auto panel = CreateTopLeftPanel();
            panel->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
            return panel;
        }

        struct CapturedPixels
        {
            std::vector<uint32_t> pixels;
            int width = 0;
            int height = 0;

            // Bounds-checked read: a coordinate outside the capture (or a short pixel buffer) fails the test.
            uint32_t At(int x, int y) const
            {
                const size_t index = static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
                if (x < 0 || y < 0 || x >= width || y >= height || index >= pixels.size())
                {
                    VERIFY_FAIL(L"Pixel read outside the captured bitmap");
                }
                return pixels[index];
            }
        };

        // Keeps the RenderTargetBitmap and its results alive until both asynchronous steps completed.
        struct CaptureState
        {
            xaml_imaging::RenderTargetBitmap^ bitmap = nullptr;
            ::Windows::Storage::Streams::IBuffer^ buffer = nullptr;
            wf::AsyncStatus renderStatus = wf::AsyncStatus::Started;
            wf::AsyncStatus pixelsStatus = wf::AsyncStatus::Started;
        };

        CapturedPixels CaptureElement(xaml::UIElement^ element)
        {
            auto state = std::make_shared<CaptureState>();
            auto renderedEvent = std::make_shared<Event>();
            auto pixelsEvent = std::make_shared<Event>();
            auto releaseBitmap = wil::scope_exit([state]()
            {
                try { RunOnUIThread([state]() { state->bitmap = nullptr; state->buffer = nullptr; }); } catch (...) {}
            });

            RunOnUIThread([&]()
            {
                state->bitmap = ref new xaml_imaging::RenderTargetBitmap();
                auto renderOperation = state->bitmap->RenderAsync(element);
                renderOperation->Completed = ref new wf::AsyncActionCompletedHandler(
                    [state, renderedEvent](wf::IAsyncAction^, wf::AsyncStatus status)
                    {
                        state->renderStatus = status;
                        renderedEvent->Set();
                    });
            });
            renderedEvent->WaitForDefault();
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(state->renderStatus));

            RunOnUIThread([&]()
            {
                auto pixelsOperation = state->bitmap->GetPixelsAsync();
                pixelsOperation->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                    [state, pixelsEvent](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, wf::AsyncStatus status)
                    {
                        state->pixelsStatus = status;
                        if (status == wf::AsyncStatus::Completed)
                        {
                            state->buffer = operation->GetResults();
                        }
                        pixelsEvent->Set();
                    });
            });
            pixelsEvent->WaitForDefault();
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(state->pixelsStatus));

            CapturedPixels captured;
            unsigned int length = 0;
            RunOnUIThread([&]()
            {
                if (state->buffer)
                {
                    captured.width = state->bitmap->PixelWidth;
                    captured.height = state->bitmap->PixelHeight;
                    length = state->buffer->Length;
                    auto bytes = ref new Platform::Array<byte>(length);
                    ::Windows::Storage::Streams::DataReader::FromBuffer(state->buffer)->ReadBytes(bytes);
                    captured.pixels.resize(length / 4);
                    for (unsigned int i = 0; i + 3 < length; i += 4)
                    {
                        captured.pixels[i / 4] = (static_cast<uint32_t>(bytes[i + 3]) << 24) | (static_cast<uint32_t>(bytes[i + 2]) << 16) |
                            (static_cast<uint32_t>(bytes[i + 1]) << 8) | static_cast<uint32_t>(bytes[i]);
                    }
                }
            });
            VERIFY_IS_GREATER_THAN(captured.width, 0);
            VERIFY_IS_GREATER_THAN(captured.height, 0);
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(captured.width * captured.height * 4), length);
            return captured;
        }

        bool IsRed(uint32_t argb)
        {
            const int red = (argb >> 16) & 0xFF;
            const int green = (argb >> 8) & 0xFF;
            const int blue = argb & 0xFF;
            return red > 150 && green < 100 && blue < 100;
        }

        bool IsBlue(uint32_t argb)
        {
            const int red = (argb >> 16) & 0xFF;
            const int green = (argb >> 8) & 0xFF;
            const int blue = argb & 0xFF;
            return blue > 150 && green < 100 && red < 100;
        }

        // True if the pixel lies within 'margin' pixels of the outline of 'bounds'.
        bool IsNearOutline(const wf::Rect& bounds, int x, int y, float margin)
        {
            const float px = x + 0.5f;
            const float py = y + 0.5f;
            const bool insideOuter =
                px >= bounds.X - margin && px <= bounds.X + bounds.Width + margin &&
                py >= bounds.Y - margin && py <= bounds.Y + bounds.Height + margin;
            const bool insideInner =
                px > bounds.X + margin && px < bounds.X + bounds.Width - margin &&
                py > bounds.Y + margin && py < bounds.Y + bounds.Height - margin;
            return insideOuter && !insideInner;
        }
    }

    bool RichTextBlockOverflowRenderingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichTextBlockOverflowRenderingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichTextBlockOverflowRenderingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches an overflow that never draws the focus rectangle of its focused hyperlink (the master RichTextBlock draws
    // only the hyperlinks it shows itself), draws it somewhere else, or keeps drawing it after focus moved away.
    void RichTextBlockOverflowRenderingIntegrationTests::VerifyOverflowDrawsDottedFocusRectForHyperlink()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml::FocusVisualKind previousFocusVisualKind = xaml::FocusVisualKind::HighVisibility;
        RunOnUIThread([&]()
        {
            previousFocusVisualKind = xaml::Application::Current->FocusVisualKind;
            xaml::Application::Current->FocusVisualKind = xaml::FocusVisualKind::DottedLine;
        });
        auto restoreFocusVisualKind = wil::scope_exit([previousFocusVisualKind]()
        {
            try
            {
                RunOnUIThread([previousFocusVisualKind]() { xaml::Application::Current->FocusVisualKind = previousFocusVisualKind; });
            }
            catch (...)
            {
            }
        });

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ startButton = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_docs::Hyperlink^ hyperlink = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { root = nullptr; startButton = nullptr; overflow = nullptr; hyperlink = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            auto richTextBlock = CreateLinkedRichTextBlock(overflow);
            overflow->Margin = xaml::ThicknessHelper::FromUniformLength(10);
            AppendParagraph(richTextBlock, L"first line");

            hyperlink = ref new xaml_docs::Hyperlink();
            hyperlink->Inlines->Append(CreateRun(L"link"));
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(CreateRun(L"before "));
            paragraph->Inlines->Append(hyperlink);
            paragraph->Inlines->Append(CreateRun(L" after"));
            richTextBlock->Blocks->Append(paragraph);

            startButton = ref new xaml_controls::Button();
            startButton->Content = L"start";
            root = CreateWhitePanel();
            root->Children->Append(startButton);
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Start from a pointer-focused Button, which shows no focus visual.
        FocusTestHelper::EnsureFocus(startButton, xaml::FocusState::Pointer);
        TestServices::WindowHelper->WaitForIdle();

        bool linkInOverflow = false;
        RunOnUIThread([&]()
        {
            linkInOverflow = ControlHelper::AreSameObject(hyperlink->ContentStart->VisualParent, overflow);
        });
        VERIFY_IS_TRUE(linkInOverflow, L"The hyperlink is shown by the overflow");
        const CapturedPixels unfocused = CaptureElement(overflow);

        bool hyperlinkFocused = false;
        xaml::FocusState hyperlinkFocusState = xaml::FocusState::Unfocused;
        RunOnUIThread([&]()
        {
            hyperlinkFocused = hyperlink->Focus(xaml::FocusState::Keyboard);
            hyperlinkFocusState = hyperlink->FocusState;
        });
        VERIFY_IS_TRUE(hyperlinkFocused);
        VERIFY_ARE_EQUAL(static_cast<int>(xaml::FocusState::Keyboard), static_cast<int>(hyperlinkFocusState));
        TestServices::WindowHelper->WaitForIdle();
        const CapturedPixels focused = CaptureElement(overflow);

        FocusTestHelper::EnsureFocus(startButton, xaml::FocusState::Pointer);
        TestServices::WindowHelper->WaitForIdle();
        const CapturedPixels refocused = CaptureElement(overflow);

        wf::Rect linkBounds;
        float startY = 0;
        float endY = -1;
        RunOnUIThread([&]()
        {
            // RenderSize is the overflow's layout size; its ActualWidth is only the width of the text it shows.
            const float scale = static_cast<float>(unfocused.width / overflow->RenderSize.Width);
            const wf::Rect start = hyperlink->ContentStart->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            const wf::Rect end = hyperlink->ContentEnd->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
            startY = start.Y;
            endY = end.Y;
            linkBounds = wf::Rect(start.X * scale, start.Y * scale, (end.X - start.X) * scale, start.Height * scale);
            LOG_OUTPUT(L"Capture %dx%d, scale %f, hyperlink pixel bounds %f,%f %fx%f", unfocused.width, unfocused.height, scale,
                linkBounds.X, linkBounds.Y, linkBounds.Width, linkBounds.Height);
        });
        VERIFY_IS_LESS_THAN(std::abs(startY - endY), 0.5f, L"The hyperlink is on one line");

        VERIFY_ARE_EQUAL(unfocused.width, focused.width);
        VERIFY_ARE_EQUAL(unfocused.height, focused.height);
        VERIFY_ARE_EQUAL(unfocused.width, refocused.width);
        VERIFY_ARE_EQUAL(unfocused.height, refocused.height);
        VERIFY_ARE_EQUAL(static_cast<size_t>(unfocused.width) * unfocused.height, unfocused.pixels.size());
        VERIFY_ARE_EQUAL(static_cast<size_t>(focused.width) * focused.height, focused.pixels.size());
        VERIFY_ARE_EQUAL(static_cast<size_t>(refocused.width) * refocused.height, refocused.pixels.size());

        const float margin = 4.0f;
        int rectanglePixels = 0;
        int changedElsewhere = 0;
        int leftAfterFocusMoved = 0;
        for (int y = 0; y < unfocused.height; y++)
        {
            for (int x = 0; x < unfocused.width; x++)
            {
                if (unfocused.At(x, y) != focused.At(x, y))
                {
                    rectanglePixels++;
                    if (!IsNearOutline(linkBounds, x, y, margin) && changedElsewhere++ < 10)
                    {
                        LOG_OUTPUT(L"Focus changed pixel %d,%d away from the hyperlink", x, y);
                    }
                }
                if (unfocused.At(x, y) != refocused.At(x, y))
                {
                    leftAfterFocusMoved++;
                }
            }
        }

        LOG_OUTPUT(L"Changed pixels: focused %d (away from the hyperlink %d), after focus moved away %d", rectanglePixels, changedElsewhere, leftAfterFocusMoved);
        // The dotted outline covers at least the hyperlink's width.
        VERIFY_IS_GREATER_THAN(rectanglePixels, static_cast<int>(linkBounds.Width));
        VERIFY_ARE_EQUAL(0, changedElsewhere);
        VERIFY_ARE_EQUAL(0, leftAfterFocusMoved);
    }

    // Catches an overflow that loses its text realizations on device lost without re-creating them (blank or partial
    // text afterwards) and a device lost that changes which text the overflow shows.
    void RichTextBlockOverflowRenderingIntegrationTests::VerifyOverflowRerendersTextAfterSimulatedDeviceLost()
    {
        TestCleanupWrapper cleanup;
        if (TestServices::Utilities->IsMockDCompDisabled)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"SimulateDeviceLost needs MockDComp, which is disabled on this machine.");
            return;
        }
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        auto releaseElements = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { overflow = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            auto richTextBlock = CreateLinkedRichTextBlock(overflow);
            AppendParagraph(richTextBlock, L"first line");
            auto red = AppendParagraph(richTextBlock, L"red red red");
            red->Foreground = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            overflow->Margin = xaml::ThicknessHelper::FromUniformLength(10);

            auto root = CreateWhitePanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        int startBefore = -1;
        int endBefore = -1;
        RunOnUIThread([&]()
        {
            startBefore = overflow->ContentStart->Offset;
            endBefore = overflow->ContentEnd->Offset;
        });
        const CapturedPixels before = CaptureElement(overflow);
        const int redBefore = static_cast<int>(std::count_if(before.pixels.begin(), before.pixels.end(), IsRed));
        LOG_OUTPUT(L"Overflow shows %d..%d with %d red pixels.", startBefore, endBefore, redBefore);
        VERIFY_IS_GREATER_THAN(redBefore, 0, L"The overflow draws its red text");

        TestServices::WindowHelper->SimulateDeviceLost();
        TestServices::WindowHelper->WaitForIdle();
        TestServices::WindowHelper->WaitForIdle();

        const CapturedPixels after = CaptureElement(overflow);
        const int redAfter = static_cast<int>(std::count_if(after.pixels.begin(), after.pixels.end(), IsRed));
        int changed = 0;
        if (after.width == before.width && after.height == before.height)
        {
            for (size_t i = 0; i < before.pixels.size(); i++)
            {
                if (before.pixels[i] != after.pixels[i])
                {
                    changed++;
                }
            }
        }
        LOG_OUTPUT(L"After device lost: %d red pixels, %d pixels differ.", redAfter, changed);
        VERIFY_ARE_EQUAL(before.width, after.width);
        VERIFY_ARE_EQUAL(before.height, after.height);
        VERIFY_ARE_EQUAL(redBefore, redAfter);
        VERIFY_ARE_EQUAL(0, changed);

        int startAfter = -1;
        int endAfter = -1;
        RunOnUIThread([&]()
        {
            startAfter = overflow->ContentStart->Offset;
            endAfter = overflow->ContentEnd->Offset;
        });
        VERIFY_ARE_EQUAL(startBefore, startAfter);
        VERIFY_ARE_EQUAL(endBefore, endAfter);
    }

    // Catches an overflow that looks for the brush of its text in text formatting of its own, which it doesn't have. The
    // render walk asks for that brush while the color of any brush of the overflow is animated.
    void RichTextBlockOverflowRenderingIntegrationTests::VerifyOverflowRendersWhileItsBrushIsAnimated()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(600, 400), 1.0f);

        xaml_media::SolidColorBrush^ brush = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlock^ detachedRichTextBlock = nullptr;
        xaml_animation::Storyboard^ storyboard = nullptr;
        auto completed = std::make_shared<Event>();
        auto completedRegistration = CreateSafeEventRegistration(xaml_animation::Storyboard, Completed);
        auto releaseElements = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { brush = nullptr; overflow = nullptr; detachedRichTextBlock = nullptr; storyboard = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            brush = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);

            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->FocusVisualPrimaryBrush = brush;
            auto richTextBlock = CreateLinkedRichTextBlock(overflow);
            richTextBlock->Foreground = brush;
            AppendParagraph(richTextBlock, L"first line");
            AppendParagraph(richTextBlock, L"second line");

            auto overflowWithoutRichTextBlock = ref new xaml_controls::RichTextBlockOverflow();
            overflowWithoutRichTextBlock->FocusVisualPrimaryBrush = brush;
            overflowWithoutRichTextBlock->Height = 30;

            auto overflowOfDetached = ref new xaml_controls::RichTextBlockOverflow();
            overflowOfDetached->FocusVisualPrimaryBrush = brush;
            detachedRichTextBlock = ref new xaml_controls::RichTextBlock();
            AppendParagraph(detachedRichTextBlock, L"not in the tree");
            LinkOverflow(detachedRichTextBlock, overflowOfDetached, 30);

            auto root = CreateWhitePanel();
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            root->Children->Append(overflowWithoutRichTextBlock);
            root->Children->Append(overflowOfDetached);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        const CapturedPixels before = CaptureElement(overflow);
        VERIFY_IS_GREATER_THAN(static_cast<int>(std::count_if(before.pixels.begin(), before.pixels.end(), IsRed)), 0, L"The overflow draws its text in red");

        LOG_OUTPUT(L"Animate the color of the brush to blue.");
        RunOnUIThread([&]()
        {
            auto animation = ref new xaml_animation::ColorAnimation();
            animation->To = Microsoft::UI::Colors::Blue;
            animation->Duration = xaml::DurationHelper::FromTimeSpan(wf::TimeSpan{ 2000000 }); // 200 ms
            xaml_animation::Storyboard::SetTarget(animation, brush);
            xaml_animation::Storyboard::SetTargetProperty(animation, L"Color");
            storyboard = ref new xaml_animation::Storyboard();
            storyboard->Children->Append(animation);
            completedRegistration.Attach(storyboard, [completed]() { completed->Set(); });
            storyboard->Begin();
        });
        completed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        const CapturedPixels after = CaptureElement(overflow);
        const int blue = static_cast<int>(std::count_if(after.pixels.begin(), after.pixels.end(), IsBlue));
        const int red = static_cast<int>(std::count_if(after.pixels.begin(), after.pixels.end(), IsRed));
        LOG_OUTPUT(L"After the animation: %d blue and %d red pixels.", blue, red);
        VERIFY_IS_GREATER_THAN(blue, 0, L"The overflow draws its text in blue");
        VERIFY_ARE_EQUAL(0, red);

        RunOnUIThread([&]() { storyboard->Stop(); });
        TestServices::WindowHelper->WaitForIdle();
    }

} } } } } }
