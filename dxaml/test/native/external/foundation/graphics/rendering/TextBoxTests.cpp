// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include "FileLoader.h"
#include "TestCleanupWrapper.h"
#include "SafeEventRegistration.h"
#include <WUCRenderingScopeGuard.h>
#include <FocusTestHelper.h>
#include "../GraphicsCoverageTestHelpers.h"

using namespace ::Windows::UI;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;
using namespace MockDComp;
using namespace ::Windows::Storage::Streams;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics {

        Platform::String^ TextBoxTests::GetResourcesPath() const
        {
            return GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\rendering\\";
        }

        bool TextBoxTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool TextBoxTests::TestSetup()
        {
            test_infra::TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool TextBoxTests::TestCleanup()
        {
            test_infra::TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        //------------------------------------------------------------------------
        // Test case: Renders a TextBox
        //------------------------------------------------------------------------
        void TextBoxTests::RenderTextBoxWith18Zoom()
        {
            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverrideWithWindowScale(wf::Size(400, 300), 1.8f);

            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Canvas, Loaded);
            auto loadedEvent = std::make_shared<Event>();
            auto renderedEvent = std::make_shared<Event>();

            RunOnUIThread([&] ()
            {
                xaml_controls::Canvas ^canvas = ref new xaml_controls::Canvas();

                xaml_controls::TextBox ^textBox = ref new xaml_controls::TextBox();
                VERIFY_IS_NOT_NULL(textBox);
                textBox->Width = 100;

                canvas->Children->Append(textBox);

                TestServices::WindowHelper->WindowContent = canvas;

                loadedRegistration.Attach(canvas, ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^, xaml::RoutedEventArgs^)
                {
                    loadedEvent->Set();
                }));
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
        }

        void TextBoxTests::StartEndHorizontalTextAlignment()
        {
            TestCleanupWrapper cleanup;

            xaml_controls::TextBox^ textBox = nullptr;
            xaml_controls::Panel^ root =
                safe_cast<xaml_controls::Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + L"TextBoxTests.xaml"));

            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;

                textBox = safe_cast<xaml_controls::TextBox^>(root->FindName(L"myTextBox"));
                VERIFY_IS_NOT_NULL(textBox);

                // HorizontalTextAlignment::Start should be the same as TextAlignment::Left
                textBox->HorizontalTextAlignment = TextAlignment::Start;
                VERIFY_IS_TRUE(textBox->TextAlignment == TextAlignment::Left);

                // HorizontalTextAlignment::End should be the same as TextAlignment::Right
                textBox->HorizontalTextAlignment = TextAlignment::End;
                VERIFY_IS_TRUE(textBox->TextAlignment == TextAlignment::Right);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBoxTests::VerifyForegroundAlphaOnlyChangeTakesEffect()
        {
            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

            auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::Canvas, Loaded);
            auto loadedEvent = std::make_shared<Event>();

            xaml_controls::TextBox^ textBox = nullptr;
            RunOnUIThread([&] ()
            {
                xaml_controls::Canvas^ canvas = ref new xaml_controls::Canvas();
                canvas->Width = 400;
                canvas->Height = 100;

                auto button = ref new xaml_controls::Button();
                canvas->Children->Append(button);

                textBox = ref new xaml_controls::TextBox();
                textBox->Foreground = ref new Media::SolidColorBrush(ColorHelper::FromArgb(0xAA, 0xBB, 0xCC, 0xDD));
                textBox->Text = L"TextBox text";

                canvas->Children->Append(textBox);

                TestServices::WindowHelper->WindowContent = canvas;

                loadedRegistration.Attach(canvas, ref new xaml::RoutedEventHandler([=](Platform::Object^, xaml::RoutedEventArgs^)
                {
                    loadedEvent->Set();
                    button->Focus(FocusState::Programmatic);
                }));
            });

            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&] ()
            {
                textBox->Foreground = ref new Media::SolidColorBrush(ColorHelper::FromArgb(0X20, 0xBB, 0xCC, 0xDD));
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
        }

        void TextBoxTests::LinesStartingWithZeroWidthCharactersRenderAfterTyping()
        {
            TestCleanupWrapper cleanup;
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

            // Each line starts with a character that has no advance of its own, so the glyph run drawn for it starts with
            // a zero-advance glyph.
            Platform::String^ initialText = L"\u0301abc\r\u200Babc\r\u200Dabc";
            xaml_controls::Canvas^ canvas = nullptr;
            xaml_controls::TextBox^ textBox = nullptr;
            auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { textBox = nullptr; canvas = nullptr; }); });
            RunOnUIThread([&]()
            {
                canvas = ref new xaml_controls::Canvas();
                canvas->Width = 400;
                canvas->Height = 300;
                textBox = ref new xaml_controls::TextBox();
                textBox->Width = 300;
                textBox->AcceptsReturn = true;
                textBox->FontFamily = ref new Media::FontFamily(L"Segoe UI");
                textBox->FontSize = 20;
                textBox->Text = initialText;
                canvas->Children->Append(textBox);
                TestServices::WindowHelper->WindowContent = canvas;
            });
            TestServices::WindowHelper->WaitForIdle();

            // Type at the end of the text: the TextBox redraws only the changed part of its view.
            FocusTestHelper::EnsureFocus(textBox, FocusState::Keyboard);
            RunOnUIThread([&]() { textBox->Select(textBox->Text->Length(), 0); });
            TestServices::KeyboardHelper->PressKeySequence(L"x");
            Platform::String^ expectedText = initialText + L"x";
            Platform::String^ text = nullptr;
            const ULONGLONG start = GetTickCount64();
            do
            {
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { text = textBox->Text; });
            } while (Platform::String::CompareOrdinal(text, expectedText) != 0 && GetTickCount64() - start < 5000);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(expectedText, text), L"The typed character is appended.");

            // Each of the three lines is drawn: in every third of the text area, the left half (where the short text is)
            // has pixels that clearly differ from the line's background, which is sampled near the right edge.
            double width = 0;
            RunOnUIThread([&]() { width = textBox->ActualWidth; });
            auto captured = CaptureElement(textBox, width);
            const int top = static_cast<int>(captured->height * 0.05);
            const int bandHeight = (captured->height - 2 * top) / 3;
            auto channelDifference = [](uint32_t a, uint32_t b)
            {
                int difference = 0;
                for (int shift = 0; shift < 32; shift += 8)
                {
                    difference = (std::max)(difference, std::abs(static_cast<int>((a >> shift) & 0xFF) - static_cast<int>((b >> shift) & 0xFF)));
                }
                return difference;
            };
            for (int band = 0; band < 3; ++band)
            {
                const int middle = top + band * bandHeight + bandHeight / 2;
                const uint32_t background = captured->pixels[static_cast<size_t>(middle) * captured->width + captured->width - 12];
                // Text covers many columns; the caret (at the end of the last line) covers one or two.
                int textPixels = 0;
                int textColumns = 0;
                for (int x = 0; x < captured->width / 2; ++x)
                {
                    int columnPixels = 0;
                    for (int y = top + band * bandHeight; y < top + (band + 1) * bandHeight; ++y)
                    {
                        columnPixels += (channelDifference(captured->pixels[static_cast<size_t>(y) * captured->width + x], background) > 96) ? 1 : 0;
                    }
                    textPixels += columnPixels;
                    textColumns += (columnPixels > 0) ? 1 : 0;
                }
                LOG_OUTPUT(L"Line %d (rows %d..%d of %d): background %08x, %d text pixels in %d columns", band, top + band * bandHeight, top + (band + 1) * bandHeight, captured->height, background, textPixels, textColumns);
                VERIFY_IS_GREATER_THAN(textPixels, 20);
                VERIFY_IS_GREATER_THAN(textColumns, 8);
            }
        }
    } }
} } } }
