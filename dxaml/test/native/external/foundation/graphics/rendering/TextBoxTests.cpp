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
                auto release = wil::scope_exit([&]()
                {
                    try
                    {
                        RunOnUIThread([&]()
                        {
                            textBox = nullptr;
                            canvas = nullptr;
                        });
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Releasing the TextBox on the UI thread failed.");
                    }
                });
                RunOnUIThread([&]()
                {
                    canvas = ref new xaml_controls::Canvas();
                    canvas->Width = 400;
                    canvas->Height = 300;
                    canvas->Background = ref new Media::SolidColorBrush(Microsoft::UI::Colors::White);
                    textBox = ref new xaml_controls::TextBox();
                    textBox->Width = 300;
                    textBox->AcceptsReturn = true;
                    textBox->FontFamily = ref new Media::FontFamily(L"Segoe UI");
                    textBox->FontSize = 20;
                    textBox->Foreground = ref new Media::SolidColorBrush(Microsoft::UI::Colors::Black);
                    textBox->Background = ref new Media::SolidColorBrush(Microsoft::UI::Colors::White);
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

                // Each of the three lines is drawn: every third of the text area contains dark text pixels.
                double width = 0;
                RunOnUIThread([&]() { width = textBox->ActualWidth; });
                auto captured = CaptureElement(textBox, width);
                const int top = static_cast<int>(captured->height * 0.05);
                const int bandHeight = (captured->height - 2 * top) / 3;
                for (int band = 0; band < 3; ++band)
                {
                    int inkPixels = 0;
                    for (int y = top + band * bandHeight; y < top + (band + 1) * bandHeight; ++y)
                    {
                        for (int x = 0; x < captured->width; ++x)
                        {
                            const uint32_t pixel = captured->pixels[static_cast<size_t>(y) * captured->width + x];
                            const int a = (pixel >> 24) & 0xFF;
                            const int r = (pixel >> 16) & 0xFF;
                            const int g = (pixel >> 8) & 0xFF;
                            const int b = pixel & 0xFF;
                            inkPixels += (a >= 0x80 && r < 96 && g < 96 && b < 96) ? 1 : 0;
                        }
                    }
                    LOG_OUTPUT(L"Line %d (rows %d..%d of %d): %d dark pixels; pixel (%d, %d) = %08x", band, top + band * bandHeight, top + (band + 1) * bandHeight, captured->height, inkPixels,
                        captured->width / 4, top + band * bandHeight + bandHeight / 2, captured->pixels[static_cast<size_t>(top + band * bandHeight + bandHeight / 2) * captured->width + captured->width / 4]);
                    VERIFY_IS_GREATER_THAN(inkPixels, 0);
                }
        }

    } }
} } } }
