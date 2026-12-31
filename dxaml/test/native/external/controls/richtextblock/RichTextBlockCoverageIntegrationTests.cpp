// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichTextBlockCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <CustomSystemFontCollectionOverride.h>
#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationEventHandler.h>
#include <UIAutomationHelper.h>
#include <TextCoverageTestHelpers.h>
#include <ControlHelper.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <initializer_list>
#include <mutex>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;
using namespace TextCoverageTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    namespace
    {
        // Text layout values are computed in fixed-point text units.
        const float c_tolerance = 0.5f;

        void VerifyAreClose(float expected, float actual, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: expected %f, actual %f", what, expected, actual);
            VERIFY_IS_TRUE(std::abs(expected - actual) <= c_tolerance, what);
        }

        bool IsNullOrEmpty(Platform::String^ text)
        {
            return text == nullptr || text->IsEmpty();
        }

        void VerifyText(Platform::String^ expected, Platform::String^ actual)
        {
            LOG_OUTPUT(L"Text '%s', expected '%s'", actual ? actual->Data() : L"(null)", expected ? expected->Data() : L"(null)");
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(expected, actual));
        }

        // The text without trailing white space and line breaks.
        std::wstring TrimEnd(Platform::String^ text)
        {
            std::wstring result = text ? text->Data() : L"";
            while (!result.empty() && iswspace(result.back()))
            {
                result.pop_back();
            }
            return result;
        }

        bool AreSameColor(::Windows::UI::Color expected, xaml_media::Brush^ brush)
        {
            auto solid = dynamic_cast<xaml_media::SolidColorBrush^>(brush);
            if (!solid)
            {
                LOG_OUTPUT(L"The brush is not a SolidColorBrush.");
                return false;
            }
            auto actual = solid->Color;
            LOG_OUTPUT(L"Color #%02X%02X%02X%02X, expected #%02X%02X%02X%02X", actual.A, actual.R, actual.G, actual.B, expected.A, expected.R, expected.G, expected.B);
            return actual.A == expected.A && actual.R == expected.R && actual.G == expected.G && actual.B == expected.B;
        }

        Platform::String^ Numbered(const wchar_t* prefix, int number)
        {
            return ref new Platform::String((std::wstring(prefix) + std::to_wstring(number)).c_str());
        }

        xaml_controls::StackPanel^ CreateTopLeftPanel()
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            return panel;
        }

        xaml_controls::RichTextBlock^ CreateRichTextBlock(double width, double fontSize)
        {
            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            richTextBlock->VerticalAlignment = xaml::VerticalAlignment::Top;
            richTextBlock->Width = width;
            richTextBlock->FontSize = fontSize;
            richTextBlock->FontFamily = ref new xaml_media::FontFamily(L"Segoe UI");
            return richTextBlock;
        }

        // Fixed 20 px line boxes, independent of the font metrics.
        void UseFixedLineHeight(xaml_controls::RichTextBlock^ richTextBlock)
        {
            richTextBlock->LineHeight = 20;
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
        }

        xaml_docs::Run^ CreateRun(Platform::String^ text)
        {
            auto run = ref new xaml_docs::Run();
            run->Text = text;
            return run;
        }

        xaml_docs::Paragraph^ AppendParagraph(xaml_controls::RichTextBlock^ richTextBlock, Platform::String^ text)
        {
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(CreateRun(text));
            richTextBlock->Blocks->Append(paragraph);
            return paragraph;
        }

        xaml_docs::Hyperlink^ CreateHyperlink(Platform::String^ text)
        {
            auto hyperlink = ref new xaml_docs::Hyperlink();
            hyperlink->Inlines->Append(CreateRun(text));
            return hyperlink;
        }

        xaml_docs::TextPointer^ At(xaml_docs::TextPointer^ start, int offset)
        {
            auto position = start->GetPositionAtOffset(offset, xaml_docs::LogicalDirection::Forward);
            VERIFY_IS_NOT_NULL(position);
            return position;
        }

        // Window coordinates of the middle of the single-line text between two positions (UI thread).
        wf::Point MiddleInWindow(xaml::UIElement^ owner, xaml_docs::TextPointer^ from, xaml_docs::TextPointer^ to)
        {
            auto first = from->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
            auto last = to->GetCharacterRect(xaml_docs::LogicalDirection::Backward);
            VERIFY_IS_GREATER_THAN(first.Height, 0.0f);
            wf::Point local((first.X + last.X) / 2, first.Y + first.Height / 2);
            return owner->TransformToVisual(nullptr)->TransformPoint(local);
        }

        // Start of the text of the paragraph's first Run (UI thread).
        xaml_docs::TextPointer^ TextStart(xaml_controls::RichTextBlock^ richTextBlock, unsigned int paragraph)
        {
            auto block = safe_cast<xaml_docs::Paragraph^>(richTextBlock->Blocks->GetAt(paragraph));
            return safe_cast<xaml_docs::Run^>(block->Inlines->GetAt(0))->ContentStart;
        }

        // Strongest (highest alpha) BGRA pixel of an element's RenderTargetBitmap capture right of local x 'fromX'.
        // The bitmap and buffer live in shared state until both RenderAsync and GetPixelsAsync have completed.
        uint32_t CaptureStrongestPixel(xaml::FrameworkElement^ element, float fromX)
        {
            struct State { xaml_media::Imaging::RenderTargetBitmap^ bitmap = nullptr; ::Windows::Storage::Streams::IBuffer^ buffer = nullptr; bool rendered = false; };
            auto state = std::make_shared<State>();
            auto rendered = std::make_shared<Event>();
            auto pixelsRead = std::make_shared<Event>();
            RunOnUIThread([&]()
            {
                state->bitmap = ref new xaml_media::Imaging::RenderTargetBitmap();
                state->bitmap->RenderAsync(element)->Completed = ref new wf::AsyncActionCompletedHandler(
                    [state, rendered](wf::IAsyncAction^, wf::AsyncStatus status) { state->rendered = status == wf::AsyncStatus::Completed; rendered->Set(); });
            });
            rendered->WaitForDefault();
            VERIFY_IS_TRUE(state->rendered);
            RunOnUIThread([&]()
            {
                state->bitmap->GetPixelsAsync()->Completed = ref new wf::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                    [state, pixelsRead](wf::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ operation, wf::AsyncStatus status)
                    {
                        if (status == wf::AsyncStatus::Completed) { state->buffer = operation->GetResults(); }
                        pixelsRead->Set();
                    });
            });
            pixelsRead->WaitForDefault();

            uint32_t strongest = 0;
            RunOnUIThread([&]()
            {
                VERIFY_IS_NOT_NULL(state->buffer);
                const int width = state->bitmap->PixelWidth;
                const int height = state->bitmap->PixelHeight;
                if (state->buffer && width > 0 && element->ActualWidth > 0 && state->buffer->Length >= static_cast<unsigned int>(width * height * 4))
                {
                    auto bytes = ref new Platform::Array<byte>(state->buffer->Length);
                    ::Windows::Storage::Streams::DataReader::FromBuffer(state->buffer)->ReadBytes(bytes);
                    const int startX = (std::max)(0, static_cast<int>(fromX * width / element->ActualWidth));
                    for (int y = 0; y < height; ++y)
                    {
                        for (int x = startX; x < width; ++x)
                        {
                            const unsigned int i = static_cast<unsigned int>((y * width + x) * 4);
                            const uint32_t pixel = (bytes[i + 3] << 24) | (bytes[i + 2] << 16) | (bytes[i + 1] << 8) | bytes[i];
                            if ((pixel >> 24) > (strongest >> 24)) { strongest = pixel; }
                        }
                    }
                }
                LOG_OUTPUT(L"Strongest pixel right of x=%.1f: #%08X (%dx%d)", fromX, strongest, width, height);
                state->bitmap = nullptr;
                state->buffer = nullptr;
            });
            return strongest;
        }

        // On-screen color (0xRRGGBB) of the pixel with the largest max(R, B) - G in a screen rectangle: a glyph core of
        // red-to-blue text (G stays 0) rather than its anti-aliased edges or a gray background.
        uint32_t CaptureMostSaturatedScreenPixel(const RECT& screenRect)
        {
            const int width = screenRect.right - screenRect.left;
            const int height = screenRect.bottom - screenRect.top;
            VERIFY_IS_TRUE(width > 0 && height > 0);
            const HDC screenDC = ::GetDC(nullptr);
            VERIFY_IS_TRUE(screenDC != nullptr);
            auto releaseScreenDC = wil::scope_exit([&]() { ::ReleaseDC(nullptr, screenDC); });
            wil::unique_hdc memoryDC(::CreateCompatibleDC(screenDC));
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = width;
            info.bmiHeader.biHeight = -height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            wil::unique_hbitmap bitmap(::CreateDIBSection(screenDC, &info, DIB_RGB_COLORS, &bits, nullptr, 0));
            VERIFY_IS_TRUE(memoryDC != nullptr && bitmap != nullptr && bits != nullptr);
            const HGDIOBJ previousBitmap = ::SelectObject(memoryDC.get(), bitmap.get());
            auto restoreBitmap = wil::scope_exit([&]() { ::SelectObject(memoryDC.get(), previousBitmap); });
            VERIFY_IS_TRUE(!!::BitBlt(memoryDC.get(), 0, 0, width, height, screenDC, screenRect.left, screenRect.top, SRCCOPY));
            ::GdiFlush();

            const uint32_t* pixels = static_cast<const uint32_t*>(bits);
            uint32_t best = 0;
            int bestSaturation = -1;
            for (int i = 0; i < width * height; i++)
            {
                const uint32_t pixel = pixels[i] & 0xFFFFFF;
                const int saturation = (std::max)(static_cast<int>(pixel >> 16), static_cast<int>(pixel & 0xFF)) - static_cast<int>((pixel >> 8) & 0xFF);
                if (saturation > bestSaturation)
                {
                    bestSaturation = saturation;
                    best = pixel;
                }
            }
            LOG_OUTPUT(L"Most saturated screen pixel in (%d,%d %dx%d): #%06X", screenRect.left, screenRect.top, width, height, best);
            return best;
        }

        xaml_automation::Provider::ITextProvider^ GetTextProvider(xaml_controls::RichTextBlock^ richTextBlock)
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(richTextBlock);
            VERIFY_IS_NOT_NULL(peer);
            auto pattern = dynamic_cast<xaml_automation::Provider::ITextProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Text));
            VERIFY_IS_NOT_NULL(pattern);
            return pattern;
        }

        // AutomationIds of the senders of TextSelectionChanged events. Written on the UIA event thread.
        struct SelectionNotifications
        {
            std::mutex lock;
            std::vector<std::wstring> senders;
            std::wstring awaitedSender;
            std::shared_ptr<Event> arrived = std::make_shared<Event>();

            // Only an event from this sender, raised from now on, ends the next wait.
            void Await(const wchar_t* sender)
            {
                std::lock_guard<std::mutex> guard(lock);
                awaitedSender = sender;
                arrived->Reset();
            }

            std::vector<std::wstring> Snapshot()
            {
                std::lock_guard<std::mutex> guard(lock);
                return senders;
            }
        };

        // Records the cached AutomationId of every TextSelectionChanged sender in the window.
        class TextSelectionChangedRecorder : public AutomationClient::AutomationEventHandlerBase<IUIAutomationEventHandler>
        {
        public:
            TextSelectionChangedRecorder(std::shared_ptr<AutomationClient::AutomationClientManager> manager, std::shared_ptr<SelectionNotifications> notifications)
                : AutomationEventHandlerBase(manager, notifications->arrived, TreeScope_Subtree)
                , m_notifications(notifications)
            {
            }

            HRESULT STDMETHODCALLTYPE HandleAutomationEvent(__RPC__in_opt IUIAutomationElement* sender, EVENTID eventId) override
            {
                if (eventId != UIA_Text_TextSelectionChangedEventId)
                {
                    return S_OK;
                }
                std::wstring id;
                wil::unique_bstr automationId;
                if (sender && SUCCEEDED(sender->get_CachedAutomationId(automationId.put())) && automationId)
                {
                    id = automationId.get();
                }
                std::lock_guard<std::mutex> guard(m_notifications->lock);
                m_notifications->senders.push_back(id);
                if (!m_notifications->awaitedSender.empty() && id == m_notifications->awaitedSender)
                {
                    m_notifications->arrived->Set();
                }
                return S_OK;
            }

            void AttachEventHandler() override
            {
                wrl::ComPtr<IUIAutomation> automation;
                wrl::ComPtr<IUIAutomationCacheRequest> cacheRequest;
                m_spAClientManager->GetAutomation(&automation);
                m_spAClientManager->GetCurrentUIAutomationElement(&m_spUIAutomationElement);
                VERIFY_SUCCEEDED(automation->CreateCacheRequest(&cacheRequest));
                VERIFY_SUCCEEDED(cacheRequest->AddProperty(UIA_AutomationIdPropertyId));
                VERIFY_SUCCEEDED(automation->AddAutomationEventHandler(UIA_Text_TextSelectionChangedEventId, m_spUIAutomationElement.Get(), m_treeScope, cacheRequest.Get(), this));
                m_attached = true;
            }

            void RemoveEventHandler() override
            {
                if (m_attached)
                {
                    wrl::ComPtr<IUIAutomation> automation;
                    m_spAClientManager->GetAutomation(&automation);
                    m_attached = false;
                    VERIFY_SUCCEEDED(automation->RemoveAutomationEventHandler(UIA_Text_TextSelectionChangedEventId, m_spUIAutomationElement.Get(), this));
                }
            }

        private:
            std::shared_ptr<SelectionNotifications> m_notifications;
            bool m_attached = false;
        };
    }

    bool RichTextBlockCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichTextBlockCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichTextBlockCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RichTextBlockCoverageIntegrationTests::VerifyInvalidPropertyValuesAndDetachedContentAccessors()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        RunOnUIThread([&]()
        {
            richTextBlock = CreateRichTextBlock(300, 20);
            richTextBlock->LineHeight = 24;
            richTextBlock->MaxLines = 2;
            AppendParagraph(richTextBlock, L"Validated");
            TestServices::WindowHelper->WindowContent = richTextBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        {
            DisableErrorReportingScopeGuard disableErrors;
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"A null FontFamily is rejected and the previous family is kept.");
                VERIFY_THROWS_WINRT(richTextBlock->FontFamily = nullptr, Platform::Exception^);
                VERIFY_IS_NOT_NULL(richTextBlock->FontFamily);
                VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Segoe UI", richTextBlock->FontFamily->Source));

                LOG_OUTPUT(L"Negative LineHeight and MaxLines are rejected; zero is accepted.");
                VERIFY_THROWS_WINRT(richTextBlock->LineHeight = -1.0, Platform::Exception^);
                VERIFY_THROWS_WINRT(richTextBlock->LineHeight = -0.5, Platform::Exception^);
                VERIFY_ARE_EQUAL(24.0, richTextBlock->LineHeight);
                richTextBlock->LineHeight = 0.0;
                VERIFY_ARE_EQUAL(0.0, richTextBlock->LineHeight);

                VERIFY_THROWS_WINRT(richTextBlock->MaxLines = -1, Platform::Exception^);
                VERIFY_ARE_EQUAL(2, richTextBlock->MaxLines);
                richTextBlock->MaxLines = 0;
                VERIFY_ARE_EQUAL(0, richTextBlock->MaxLines);

                LOG_OUTPUT(L"OverflowContentTarget accepts only a RichTextBlockOverflow.");
                VERIFY_THROWS_WINRT(richTextBlock->SetValue(xaml_controls::RichTextBlock::OverflowContentTargetProperty, ref new xaml_controls::Border()), Platform::Exception^);
                VERIFY_THROWS_WINRT(richTextBlock->SetValue(xaml_controls::RichTextBlock::OverflowContentTargetProperty, ref new Platform::Box<int>(5)), Platform::Exception^);
                VERIFY_IS_NULL(richTextBlock->OverflowContentTarget);

                LOG_OUTPUT(L"Markup with a negative LineHeight or MaxLines does not load.");
                VERIFY_THROWS_WINRT(xaml_markup::XamlReader::Load(L"<RichTextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' LineHeight='-5'/>"), Platform::Exception^);
                VERIFY_THROWS_WINRT(xaml_markup::XamlReader::Load(L"<RichTextBlock xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' MaxLines='-1'/>"), Platform::Exception^);
            });
        }

        RunOnUIThread([&]()
        {
            richTextBlock->HighContrastAdjustment = xaml::ElementHighContrastAdjustment::None;
            VERIFY_ARE_EQUAL(xaml::ElementHighContrastAdjustment::None, richTextBlock->HighContrastAdjustment);
            richTextBlock->HighContrastAdjustment = xaml::ElementHighContrastAdjustment::Auto;
            VERIFY_ARE_EQUAL(xaml::ElementHighContrastAdjustment::Auto, richTextBlock->HighContrastAdjustment);

            LOG_OUTPUT(L"ContentStart and ContentEnd of RichTextBlocks whose blocks were never created describe empty content.");
            auto first = ref new xaml_controls::RichTextBlock();
            auto start = first->ContentStart;
            VERIFY_IS_NOT_NULL(start);
            VERIFY_ARE_EQUAL(0u, first->Blocks->Size);
            VERIFY_ARE_EQUAL(start->Offset, first->ContentEnd->Offset);

            auto second = ref new xaml_controls::RichTextBlock();
            auto end = second->ContentEnd;
            VERIFY_IS_NOT_NULL(end);
            VERIFY_ARE_EQUAL(second->ContentStart->Offset, end->Offset);
            VERIFY_ARE_EQUAL(0u, second->Blocks->Size);

            LOG_OUTPUT(L"The automation name of such a RichTextBlock is empty until it gets text.");
            auto third = ref new xaml_controls::RichTextBlock();
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(third);
            VERIFY_IS_NOT_NULL(peer);
            VERIFY_IS_TRUE(IsNullOrEmpty(peer->GetName()));
            AppendParagraph(third, L"abc");
            VERIFY_ARE_EQUAL(std::wstring(L"abc"), TrimEnd(peer->GetName()));

            richTextBlock = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyStyleSetterLineHeightAndMaxLinesApply()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ styled = nullptr;
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <StackPanel.Resources>"
                L"    <Style x:Key='lines' TargetType='RichTextBlock'>"
                L"      <Setter Property='LineStackingStrategy' Value='BlockLineHeight'/>"
                L"      <Setter Property='LineHeight' Value='30'/>"
                L"      <Setter Property='MaxLines' Value='2'/>"
                L"    </Style>"
                L"  </StackPanel.Resources>"
                L"  <RichTextBlock x:Name='styled' Style='{StaticResource lines}' Width='300' FontSize='14'>"
                L"    <Paragraph>One</Paragraph><Paragraph>Two</Paragraph><Paragraph>Three</Paragraph><Paragraph>Four</Paragraph>"
                L"  </RichTextBlock>"
                L"</StackPanel>"));
            styled = safe_cast<xaml_controls::RichTextBlock^>(root->FindName(L"styled"));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Style setters supply LineHeight and MaxLines: two 30 px lines of the four paragraphs are shown.");
            VERIFY_ARE_EQUAL(30.0, styled->LineHeight);
            VERIFY_ARE_EQUAL(2, styled->MaxLines);
            VERIFY_ARE_EQUAL(xaml::DependencyProperty::UnsetValue, styled->ReadLocalValue(xaml_controls::RichTextBlock::LineHeightProperty));
            LOG_OUTPUT(L"Height %f", styled->DesiredSize.Height);
            VerifyAreClose(60, styled->DesiredSize.Height, L"Two lines of 30 px");

            LOG_OUTPUT(L"A local value overrides the Style.");
            styled->MaxLines = 3;
            styled->LineHeight = 25;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(3, styled->MaxLines);
            VERIFY_ARE_EQUAL(25.0, styled->LineHeight);
            LOG_OUTPUT(L"Height %f", styled->DesiredSize.Height);
            VerifyAreClose(75, styled->DesiredSize.Height, L"Three lines of 25 px");
            styled = nullptr;
        });
    }

    // Catches a check of LineHeight or MaxLines that takes the value of a key frame for a number before it is converted.
    void RichTextBlockCoverageIntegrationTests::VerifyVisualStateKeyFramesSetLineHeightAndMaxLines()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::UserControl^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::UserControl^>(xaml_markup::XamlReader::Load(
                L"<UserControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel Width='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"    <VisualStateManager.VisualStateGroups>"
                L"      <VisualStateGroup x:Name='widths'>"
                L"        <VisualState x:Name='wide'/>"
                L"        <VisualState x:Name='narrow'>"
                L"          <Storyboard>"
                L"            <ObjectAnimationUsingKeyFrames Storyboard.TargetName='textBlock' Storyboard.TargetProperty='LineHeight'>"
                L"              <DiscreteObjectKeyFrame KeyTime='0' Value='40'/>"
                L"            </ObjectAnimationUsingKeyFrames>"
                L"            <ObjectAnimationUsingKeyFrames Storyboard.TargetName='textBlock' Storyboard.TargetProperty='MaxLines'>"
                L"              <DiscreteObjectKeyFrame KeyTime='0' Value='2'/>"
                L"            </ObjectAnimationUsingKeyFrames>"
                L"            <ObjectAnimationUsingKeyFrames Storyboard.TargetName='richTextBlock' Storyboard.TargetProperty='LineHeight'>"
                L"              <DiscreteObjectKeyFrame KeyTime='0' Value='40'/>"
                L"            </ObjectAnimationUsingKeyFrames>"
                L"            <ObjectAnimationUsingKeyFrames Storyboard.TargetName='richTextBlock' Storyboard.TargetProperty='MaxLines'>"
                L"              <DiscreteObjectKeyFrame KeyTime='0' Value='2'/>"
                L"            </ObjectAnimationUsingKeyFrames>"
                L"            <ObjectAnimationUsingKeyFrames Storyboard.TargetName='overflow' Storyboard.TargetProperty='MaxLines'>"
                L"              <DiscreteObjectKeyFrame KeyTime='0' Value='1'/>"
                L"            </ObjectAnimationUsingKeyFrames>"
                L"          </Storyboard>"
                L"        </VisualState>"
                L"      </VisualStateGroup>"
                L"    </VisualStateManager.VisualStateGroups>"
                L"    <TextBlock x:Name='textBlock' FontSize='14' LineStackingStrategy='BlockLineHeight'>One<LineBreak/>Two<LineBreak/>Three<LineBreak/>Four</TextBlock>"
                L"    <RichTextBlock x:Name='richTextBlock' FontSize='14' LineStackingStrategy='BlockLineHeight'>"
                L"      <Paragraph>One</Paragraph><Paragraph>Two</Paragraph><Paragraph>Three</Paragraph><Paragraph>Four</Paragraph>"
                L"    </RichTextBlock>"
                L"    <RichTextBlockOverflow x:Name='overflow'/>"
                L"  </StackPanel>"
                L"</UserControl>"));
            textBlock = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"textBlock"));
            richTextBlock = safe_cast<xaml_controls::RichTextBlock^>(root->FindName(L"richTextBlock"));
            overflow = safe_cast<xaml_controls::RichTextBlockOverflow^>(root->FindName(L"overflow"));
            richTextBlock->OverflowContentTarget = overflow;
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        float textBlockHeight = 0;
        float richTextBlockHeight = 0;
        RunOnUIThread([&]()
        {
            textBlockHeight = textBlock->DesiredSize.Height;
            richTextBlockHeight = richTextBlock->DesiredSize.Height;
            VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(root, L"narrow", false));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The key frames limit the texts to two lines of 40 px, and the overflow to one.");
            VERIFY_ARE_EQUAL(40.0, textBlock->LineHeight);
            VERIFY_ARE_EQUAL(2, textBlock->MaxLines);
            VerifyAreClose(80, textBlock->DesiredSize.Height, L"Height of the TextBlock");
            VERIFY_ARE_EQUAL(40.0, richTextBlock->LineHeight);
            VERIFY_ARE_EQUAL(2, richTextBlock->MaxLines);
            VerifyAreClose(80, richTextBlock->DesiredSize.Height, L"Height of the RichTextBlock");
            VERIFY_ARE_EQUAL(1, overflow->MaxLines);
            VerifyAreClose(40, overflow->DesiredSize.Height, L"Height of the RichTextBlockOverflow");
            VERIFY_IS_TRUE(xaml::VisualStateManager::GoToState(root, L"wide", false));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"When the state ends, the texts have no limit again.");
            VERIFY_ARE_EQUAL(0.0, textBlock->LineHeight);
            VERIFY_ARE_EQUAL(0, textBlock->MaxLines);
            VerifyAreClose(textBlockHeight, textBlock->DesiredSize.Height, L"Height of the TextBlock");
            VERIFY_ARE_EQUAL(0.0, richTextBlock->LineHeight);
            VERIFY_ARE_EQUAL(0, richTextBlock->MaxLines);
            VerifyAreClose(richTextBlockHeight, richTextBlock->DesiredSize.Height, L"Height of the RichTextBlock");
            VERIFY_ARE_EQUAL(0, overflow->MaxLines);
            root = nullptr;
            textBlock = nullptr;
            richTextBlock = nullptr;
            overflow = nullptr;
        });
    }

    // Catches key frames of LineHeight or MaxLines that end the app, or that set a wrong value without an error. Width is
    // the reference for the error, because it was always checked after the conversion.
    void RichTextBlockCoverageIntegrationTests::VerifyLineHeightAndMaxLinesKeyFramesAreValidated()
    {
        TestCleanupWrapper cleanup;

        struct Target
        {
            const wchar_t* name;
            const wchar_t* propertyName;
            xaml::FrameworkElement^ element;
            xaml::DependencyProperty^ dependencyProperty;
            Platform::Object^ otherNumber;
        };
        std::vector<Target> targets;
        RunOnUIThread([&]()
        {
            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->Text = L"Text";
            textBlock->LineHeight = 3;
            textBlock->MaxLines = 3;
            auto richTextBlock = CreateRichTextBlock(300, 14);
            AppendParagraph(richTextBlock, L"Text");
            richTextBlock->LineHeight = 3;
            richTextBlock->MaxLines = 3;
            auto overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->MaxLines = 3;

            targets.push_back({ L"TextBlock", L"LineHeight", textBlock, xaml_controls::TextBlock::LineHeightProperty, ref new Platform::Box<int>(5) });
            targets.push_back({ L"TextBlock", L"MaxLines", textBlock, xaml_controls::TextBlock::MaxLinesProperty, ref new Platform::Box<double>(5) });
            targets.push_back({ L"RichTextBlock", L"LineHeight", richTextBlock, xaml_controls::RichTextBlock::LineHeightProperty, ref new Platform::Box<int>(5) });
            targets.push_back({ L"RichTextBlock", L"MaxLines", richTextBlock, xaml_controls::RichTextBlock::MaxLinesProperty, ref new Platform::Box<double>(5) });
            targets.push_back({ L"RichTextBlockOverflow", L"MaxLines", overflow, xaml_controls::RichTextBlockOverflow::MaxLinesProperty, ref new Platform::Box<double>(5) });

            auto panel = CreateTopLeftPanel();
            panel->Children->Append(textBlock);
            panel->Children->Append(richTextBlock);
            panel->Children->Append(overflow);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto readValue = [](const Target& target)
        {
            auto value = safe_cast<wf::IPropertyValue^>(target.element->GetValue(target.dependencyProperty));
            return value->Type == wf::PropertyType::Int32 ? static_cast<double>(value->GetInt32()) : value->GetDouble();
        };

        // Applies a key frame at once, as a visual state does, and reads the property while the storyboard holds the value.
        // The storyboard is stopped before the next frame, which would raise the error again.
        auto animate = [&](const Target& target, Platform::String^ propertyName, Platform::Object^ value, double* animatedValue)
        {
            auto keyFrame = ref new xaml_animation::DiscreteObjectKeyFrame();
            keyFrame->KeyTime = xaml_animation::KeyTimeHelper::FromTimeSpan(wf::TimeSpan{ 0 });
            keyFrame->Value = value;
            auto animation = ref new xaml_animation::ObjectAnimationUsingKeyFrames();
            animation->KeyFrames->Append(keyFrame);
            xaml_animation::Storyboard::SetTarget(animation, target.element);
            xaml_animation::Storyboard::SetTargetProperty(animation, propertyName);
            auto storyboard = ref new xaml_animation::Storyboard();
            storyboard->Children->Append(animation);
            storyboard->Begin();
            HRESULT hr = S_OK;
            try
            {
                storyboard->SeekAlignedToLastTick(wf::TimeSpan{ 0 });
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
            *animatedValue = readValue(target);
            storyboard->Stop();
            return hr;
        };

        {
            DisableErrorReportingScopeGuard disableErrors;
            RunOnUIThread([&]()
            {
                for (const Target& target : targets)
                {
                    double animatedValue = 0;
                    HRESULT hr = animate(target, ref new Platform::String(target.propertyName), target.otherNumber, &animatedValue);
                    LOG_OUTPUT(L"%s.%s from a number of another type: 0x%08X, value %f", target.name, target.propertyName, static_cast<unsigned int>(hr), animatedValue);
                    VERIFY_ARE_EQUAL(S_OK, hr);
                    VERIFY_ARE_EQUAL(5.0, animatedValue);
                    VERIFY_ARE_EQUAL(3.0, readValue(target));

                    for (const wchar_t* text : { L"abc", L"-1" })
                    {
                        auto value = ref new Platform::String(text);
                        const HRESULT widthHr = animate(target, L"Width", value, &animatedValue);
                        hr = animate(target, ref new Platform::String(target.propertyName), value, &animatedValue);
                        LOG_OUTPUT(L"%s.%s from '%s': 0x%08X, Width 0x%08X", target.name, target.propertyName, text, static_cast<unsigned int>(hr), static_cast<unsigned int>(widthHr));
                        VERIFY_FAILED(widthHr);
                        VERIFY_ARE_EQUAL(widthHr, hr);
                        VERIFY_ARE_EQUAL(3.0, animatedValue, L"A value that is refused changes nothing");
                        VERIFY_ARE_EQUAL(3.0, readValue(target));
                    }

                    LOG_OUTPUT(L"%s.%s cannot be null.", target.name, target.propertyName);
                    VERIFY_THROWS_WINRT(target.element->SetValue(target.dependencyProperty, nullptr), Platform::Exception^);
                    VERIFY_ARE_EQUAL(3.0, readValue(target));
                }
            });
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            for (const Target& target : targets)
            {
                VERIFY_ARE_EQUAL(3.0, readValue(target));
            }
            targets.clear();
        });
    }

    // Catches a check of Paragraph.Margin that reads a non-Thickness resource object as a Thickness and ends the app.
    void RichTextBlockCoverageIntegrationTests::VerifyParagraphMarginAppliesStringResourceAndRejectsBrushThemeResource()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        auto load = [](const std::wstring& resource, const std::wstring& marginMarkup)
        {
            const std::wstring markup =
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <StackPanel.Resources>" + resource + L"</StackPanel.Resources>"
                L"  <RichTextBlock><Paragraph x:Name='paragraph' Margin='" + marginMarkup + L"'>Text</Paragraph></RichTextBlock>"
                L"</StackPanel>";
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            return safe_cast<xaml_docs::Paragraph^>(root->FindName(L"paragraph"));
        };

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A String resource sets the Margin of a Paragraph on all sides. A Brush through ThemeResource fails to load.");
            auto margin = load(L"<x:String x:Key='space'>12</x:String>", L"{StaticResource space}")->Margin;
            VERIFY_ARE_EQUAL(12.0, margin.Left);
            VERIFY_ARE_EQUAL(12.0, margin.Top);
            VERIFY_ARE_EQUAL(12.0, margin.Right);
            VERIFY_ARE_EQUAL(12.0, margin.Bottom);
            VERIFY_THROWS_WINRT(load(L"<SolidColorBrush x:Key='brush' Color='Red'/>", L"{ThemeResource brush}"), Platform::Exception^);
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyParagraphMarginAndTextIndentChangesRemeasure()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        RunOnUIThread([&]()
        {
            auto root = CreateTopLeftPanel();
            richTextBlock = CreateRichTextBlock(300, 14);
            UseFixedLineHeight(richTextBlock);
            AppendParagraph(richTextBlock, L"First");
            AppendParagraph(richTextBlock, L"Middle text");
            AppendParagraph(richTextBlock, L"Last");
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Height of the RichTextBlock and text origin of each paragraph (UI thread).
        struct Layout { float height; wf::Rect text[3]; };
        auto measure = [&]()
        {
            Layout layout{ richTextBlock->DesiredSize.Height, {} };
            for (unsigned int i = 0; i < 3; i++)
            {
                layout.text[i] = TextStart(richTextBlock, i)->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
                LOG_OUTPUT(L"Paragraph %u text at %f,%f", i, layout.text[i].X, layout.text[i].Y);
            }
            LOG_OUTPUT(L"Height %f", layout.height);
            return layout;
        };

        Layout initial{};
        RunOnUIThread([&]()
        {
            initial = measure();
            VerifyAreClose(60, initial.height, L"Three 20 px lines");
            richTextBlock->Blocks->GetAt(1)->Margin = xaml::ThicknessHelper::FromLengths(7, 20, 0, 10);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The middle paragraph's margin moves it by its left and top margin, moves the next paragraph down by both vertical margins and grows the height.");
            auto layout = measure();
            VerifyAreClose(initial.height + 30, layout.height, L"Height after the margin change");
            VerifyAreClose(initial.text[0].Y, layout.text[0].Y, L"First paragraph top");
            VerifyAreClose(initial.text[1].X + 7, layout.text[1].X, L"Middle paragraph left");
            VerifyAreClose(initial.text[1].Y + 20, layout.text[1].Y, L"Middle paragraph top");
            VerifyAreClose(initial.text[2].X, layout.text[2].X, L"Last paragraph left");
            VerifyAreClose(initial.text[2].Y + 30, layout.text[2].Y, L"Last paragraph top");

            safe_cast<xaml_docs::Paragraph^>(richTextBlock->Blocks->GetAt(1))->TextIndent = 30;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The text indent moves only the middle paragraph's first line, horizontally.");
            auto layout = measure();
            VerifyAreClose(initial.height + 30, layout.height, L"Height after the indent change");
            VerifyAreClose(initial.text[1].X + 37, layout.text[1].X, L"Middle paragraph left");
            VerifyAreClose(initial.text[1].Y + 20, layout.text[1].Y, L"Middle paragraph top");
            VerifyAreClose(initial.text[2].X, layout.text[2].X, L"Last paragraph left");
            VerifyAreClose(initial.text[2].Y + 30, layout.text[2].Y, L"Last paragraph top");

            richTextBlock = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyOverflowTargetRelinkingAndStealing()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ first = nullptr;
        xaml_controls::RichTextBlock^ second = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ otherOverflow = nullptr;

        // Six one-line paragraphs; two of them fit in the 40 px high RichTextBlock.
        auto createSource = [](const wchar_t* prefix)
        {
            auto source = CreateRichTextBlock(300, 14);
            UseFixedLineHeight(source);
            source->Height = 40;
            for (int i = 0; i < 6; i++)
            {
                AppendParagraph(source, Numbered(prefix, i));
            }
            return source;
        };
        // Height of the character rectangle of a paragraph's text: 0 when no element displays it.
        auto lineHeightAt = [](xaml_controls::RichTextBlock^ source, unsigned int index)
        {
            return At(TextStart(source, index), 1)->GetCharacterRect(xaml_docs::LogicalDirection::Forward).Height;
        };
        auto displayedBy = [](xaml_controls::RichTextBlock^ source, unsigned int index)
        {
            return At(TextStart(source, index), 1)->VisualParent;
        };

        RunOnUIThread([&]()
        {
            auto root = CreateTopLeftPanel();
            first = createSource(L"A");
            second = createSource(L"B");
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 300;
            overflow->Height = 100;
            otherOverflow = ref new xaml_controls::RichTextBlockOverflow();
            otherOverflow->Width = 300;
            otherOverflow->Height = 100;
            first->OverflowContentTarget = overflow;
            root->Children->Append(first);
            root->Children->Append(overflow);
            root->Children->Append(second);
            root->Children->Append(otherOverflow);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(first, overflow->ContentSource));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(overflow, displayedBy(first, 3)));
            VERIFY_IS_NULL(otherOverflow->ContentSource);
            VERIFY_IS_GREATER_THAN(lineHeightAt(first, 3), 0.0f);

            first->Select(At(TextStart(first, 0), 0), At(TextStart(first, 0), 2));
            VerifyText(L"A0", first->SelectedText);

            LOG_OUTPUT(L"The second RichTextBlock takes over the overflow of the first one.");
            second->OverflowContentTarget = overflow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(second, overflow->ContentSource));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(overflow, second->OverflowContentTarget));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(overflow, displayedBy(second, 3)));
            VERIFY_IS_GREATER_THAN(lineHeightAt(second, 3), 0.0f);

            LOG_OUTPUT(L"The first RichTextBlock is standalone again: its hidden lines are not displayed and its selection is kept and still works.");
            VERIFY_IS_NULL(first->OverflowContentTarget);
            VERIFY_ARE_EQUAL(0.0f, lineHeightAt(first, 3));
            VerifyText(L"A0", first->SelectedText);
            first->Select(At(TextStart(first, 1), 0), At(TextStart(first, 1), 2));
            VerifyText(L"A1", first->SelectedText);

            LOG_OUTPUT(L"Retargeting releases the previous overflow.");
            second->OverflowContentTarget = otherOverflow;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(overflow->ContentSource);
            VERIFY_IS_FALSE(overflow->HasOverflowContent);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(second, otherOverflow->ContentSource));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(otherOverflow, displayedBy(second, 3)));

            second->Select(At(TextStart(second, 0), 0), At(TextStart(second, 0), 2));
            VerifyText(L"B0", second->SelectedText);

            LOG_OUTPUT(L"Clearing the target releases the overflow and keeps the selection.");
            second->OverflowContentTarget = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(otherOverflow->ContentSource);
            VERIFY_IS_NULL(second->OverflowContentTarget);
            VERIFY_ARE_EQUAL(0.0f, lineHeightAt(second, 3));
            VerifyText(L"B0", second->SelectedText);

            first = nullptr;
            second = nullptr;
            overflow = nullptr;
            otherOverflow = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyFontScaleChangeRemeasuresRichTextBlock()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ scaled = nullptr;
        xaml_controls::RichTextBlock^ unscaled = nullptr;
        RunOnUIThread([&]()
        {
            auto root = CreateTopLeftPanel();
            scaled = CreateRichTextBlock(300, 20);
            AppendParagraph(scaled, L"Scaled text");
            unscaled = CreateRichTextBlock(300, 20);
            unscaled->IsTextScaleFactorEnabled = false;
            AppendParagraph(unscaled, L"Unscaled text");
            root->Children->Append(scaled);
            root->Children->Append(unscaled);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        double scaledHeight = 0;
        double unscaledHeight = 0;
        RunOnUIThread([&]()
        {
            scaledHeight = scaled->ActualHeight;
            unscaledHeight = unscaled->ActualHeight;
            LOG_OUTPUT(L"Heights at scale 1: %f and %f", scaledHeight, unscaledHeight);
            VERIFY_IS_GREATER_THAN(scaledHeight, 0.0);
            VerifyAreClose(static_cast<float>(unscaledHeight), static_cast<float>(scaledHeight), L"Both RichTextBlocks have the same height at scale 1");
        });

        {
            FontScaleOverride fontScale(1.5f);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"Heights at scale 1.5: %f and %f", scaled->ActualHeight, unscaled->ActualHeight);
                // A 20 px font scales to about 25 px at a 150% text scale factor.
                VERIFY_IS_GREATER_THAN(scaled->ActualHeight, scaledHeight * 1.15);
                VERIFY_ARE_EQUAL(unscaledHeight, unscaled->ActualHeight);
            });
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Restoring the scale restores the size.");
            VerifyAreClose(static_cast<float>(scaledHeight), static_cast<float>(scaled->ActualHeight), L"Height after restoring the scale");
            VERIFY_ARE_EQUAL(unscaledHeight, unscaled->ActualHeight);
            scaled = nullptr;
            unscaled = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifySelectionChangeRaisesUiaTextSelectionChanged()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::RichTextBlock^ first = nullptr;
        xaml_controls::RichTextBlock^ second = nullptr;
        auto firstChanges = std::make_shared<Event>();
        auto secondChanges = std::make_shared<Event>();
        auto firstRegistration = CreateSafeEventRegistration(xaml_controls::RichTextBlock, SelectionChanged);
        auto secondRegistration = CreateSafeEventRegistration(xaml_controls::RichTextBlock, SelectionChanged);

        RunOnUIThread([&]()
        {
            root = CreateTopLeftPanel();
            first = CreateRichTextBlock(300, 20);
            xaml_automation::AutomationProperties::SetAutomationId(first, L"rtb1");
            AppendParagraph(first, L"Alpha beta gamma");
            root->Children->Append(first);
            firstRegistration.Attach(first, [firstChanges]() { firstChanges->Set(); });
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(first));
        });

        auto notifications = std::make_shared<SelectionNotifications>();
        wrl::ComPtr<TextSelectionChangedRecorder> recorder;
        auto removeHandlerOnExit = wil::scope_exit([&recorder]()
        {
            try
            {
                if (recorder)
                {
                    UIAutomationHelper::RunOnCorrectThreadForUIA([&]() { recorder->RemoveEventHandler(); });
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the TextSelectionChanged handler failed.");
            }
        });
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
            recorder.Attach(new TextSelectionChangedRecorder(manager, notifications));
            recorder->AttachEventHandler();
        });
        VERIFY_IS_NOT_NULL(recorder.Get());
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A selection change is reported to the client from the RichTextBlock.");
        notifications->Await(L"rtb1");
        RunOnUIThread([&]()
        {
            auto start = TextStart(first, 0);
            first->Select(At(start, 0), At(start, 5));
            VerifyText(L"Alpha", first->SelectedText);
        });
        VERIFY_IS_TRUE(notifications->arrived->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(1, firstChanges->TimesFired()); });

        LOG_OUTPUT(L"A RichTextBlock that has no automation peer yet creates one when its selection changes, so its next change is reported.");
        RunOnUIThread([&]()
        {
            second = CreateRichTextBlock(300, 20);
            xaml_automation::AutomationProperties::SetAutomationId(second, L"rtb2");
            AppendParagraph(second, L"Delta epsilon");
            secondRegistration.Attach(second, [secondChanges]() { secondChanges->Set(); });
            root->Children->Append(second);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto start = TextStart(second, 0);
            second->Select(At(start, 0), At(start, 5));
            VerifyText(L"Delta", second->SelectedText);
        });
        TestServices::WindowHelper->WaitForIdle();

        notifications->Await(L"rtb2");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, secondChanges->TimesFired());
            auto start = TextStart(second, 0);
            second->Select(At(start, 6), At(start, 13));
            VerifyText(L"epsilon", second->SelectedText);
        });
        VERIFY_IS_TRUE(notifications->arrived->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();

        // Not covered: turning IsTextSelectionEnabled off with a non-empty selection should raise SelectionChanged, but
        // CRichTextBlock::OnSelectionEnabledChanged tests IsSelectionEnabled() after the new (false) value is stored, so it
        // never raises it. Once fixed, assert one SelectionChanged here and an empty SelectedText.
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Selecting in one RichTextBlock leaves the other's selection and events unchanged.");
            VERIFY_ARE_EQUAL(1, firstChanges->TimesFired());
            VERIFY_ARE_EQUAL(2, secondChanges->TimesFired());
            VerifyText(L"Alpha", first->SelectedText);
        });

        LOG_OUTPUT(L"Every reported sender is one of the two RichTextBlocks.");
        for (const auto& sender : notifications->Snapshot())
        {
            LOG_OUTPUT(L"TextSelectionChanged from '%s'", sender.c_str());
            VERIFY_IS_TRUE(sender == L"rtb1" || sender == L"rtb2");
        }

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]() { recorder->RemoveEventHandler(); });
        RunOnUIThread([&]()
        {
            root = nullptr;
            first = nullptr;
            second = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyTextPatternRangeFromChildFindsNestedHyperlinks()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        RunOnUIThread([&]()
        {
            auto root = CreateTopLeftPanel();
            richTextBlock = CreateRichTextBlock(360, 20);

            // Hyperlinks directly in the paragraph, in a Span and in Bold/Italic, plus an empty Span and an empty paragraph.
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(CreateRun(L"Links "));
            paragraph->Inlines->Append(CreateHyperlink(L"one"));
            paragraph->Inlines->Append(CreateRun(L" "));
            auto span = ref new xaml_docs::Span();
            span->Inlines->Append(CreateHyperlink(L"two"));
            paragraph->Inlines->Append(span);
            paragraph->Inlines->Append(CreateRun(L" "));
            auto italic = ref new xaml_docs::Italic();
            italic->Inlines->Append(CreateHyperlink(L"three"));
            auto bold = ref new xaml_docs::Bold();
            bold->Inlines->Append(italic);
            paragraph->Inlines->Append(bold);
            paragraph->Inlines->Append(ref new xaml_docs::Span());
            richTextBlock->Blocks->Append(paragraph);
            richTextBlock->Blocks->Append(ref new xaml_docs::Paragraph());

            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textProvider = GetTextProvider(richTextBlock);
            auto children = textProvider->DocumentRange->GetChildren();
            VERIFY_IS_NOT_NULL(children);
            VERIFY_ARE_EQUAL(3u, children->Length);
            if (children->Length != 3)
            {
                return;
            }

            LOG_OUTPUT(L"RangeFromChild returns the text of each Hyperlink, wherever it is nested.");
            std::vector<std::wstring> texts;
            for (auto child : children)
            {
                auto range = textProvider->RangeFromChild(child);
                VERIFY_IS_NOT_NULL(range);
                if (range)
                {
                    texts.push_back(range->GetText(-1)->Data());
                    LOG_OUTPUT(L"Range text '%s'", texts.back().c_str());
                }
            }
            VERIFY_ARE_EQUAL(3u, texts.size());
            for (const wchar_t* expected : { L"one", L"two", L"three" })
            {
                VERIFY_ARE_EQUAL(1, static_cast<int>(std::count(texts.begin(), texts.end(), std::wstring(expected))), expected);
            }

            LOG_OUTPUT(L"A RichTextBlock without content has no range for a Hyperlink of another RichTextBlock.");
            auto other = ref new xaml_controls::RichTextBlock();
            auto otherTextProvider = GetTextProvider(other);
            VERIFY_IS_NULL(otherTextProvider->RangeFromChild(children[0]));
            VERIFY_ARE_EQUAL(0u, other->Blocks->Size);

            richTextBlock = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyHyperlinkPointerStateTransitions()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        const ::Windows::UI::Color normal = mu::Colors::Blue;
        const ::Windows::UI::Color pointerOver = mu::Colors::Green;
        const ::Windows::UI::Color pressed = mu::Colors::Red;

        xaml::ResourceDictionary^ colors = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlock^ unselectable = nullptr;
        xaml_docs::Hyperlink^ linkA = nullptr;
        xaml_docs::Hyperlink^ linkB = nullptr;
        xaml_docs::Run^ gap = nullptr;
        auto clicksA = std::make_shared<Event>();
        auto clicksB = std::make_shared<Event>();
        auto captureLost = std::make_shared<Event>();
        auto capturePressedPointer = std::make_shared<bool>(false);
        // WaitForIdle does not wait for injected input, so every step waits for the pointer event it causes.
        auto movedToTarget = std::make_shared<Event>();
        auto pointerPressed = std::make_shared<Event>();
        auto pointerReleased = std::make_shared<Event>();
        auto moveTarget = std::make_shared<wf::Point>();
        auto clickARegistration = CreateSafeEventRegistration(xaml_docs::Hyperlink, Click);
        auto clickBRegistration = CreateSafeEventRegistration(xaml_docs::Hyperlink, Click);
        auto captureLostRegistration = CreateSafeEventRegistration(xaml::UIElement, PointerCaptureLost);

        RunOnUIThread([&]()
        {
            colors = safe_cast<xaml::ResourceDictionary^>(xaml_markup::XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"<SolidColorBrush x:Key='HyperlinkForeground' Color='Blue'/>"
                L"<SolidColorBrush x:Key='HyperlinkForegroundPointerOver' Color='Green'/>"
                L"<SolidColorBrush x:Key='HyperlinkForegroundPressed' Color='Red'/>"
                L"</ResourceDictionary>"));
            xaml::Application::Current->Resources->MergedDictionaries->Append(colors);

            auto root = CreateTopLeftPanel();
            richTextBlock = CreateRichTextBlock(360, 24);
            richTextBlock->TextWrapping = xaml::TextWrapping::NoWrap;
            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(CreateRun(L"Go "));
            linkA = CreateHyperlink(L"AAAA");
            paragraph->Inlines->Append(linkA);
            gap = CreateRun(L" plain text ");
            paragraph->Inlines->Append(gap);
            linkB = CreateHyperlink(L"BBBB");
            paragraph->Inlines->Append(linkB);
            richTextBlock->Blocks->Append(paragraph);

            unselectable = CreateRichTextBlock(360, 24);
            unselectable->IsTextSelectionEnabled = false;
            AppendParagraph(unselectable, L"Not selectable");

            root->Children->Append(richTextBlock);
            root->Children->Append(unselectable);

            clickARegistration.Attach(linkA, [clicksA]() { clicksA->Set(); });
            clickBRegistration.Attach(linkB, [clicksB]() { clicksB->Set(); });
            captureLostRegistration.Attach(richTextBlock, [captureLost]() { captureLost->Set(); });
            // The Hyperlink handles the press, so capture from a handledEventsToo handler when asked to.
            richTextBlock->AddHandler(xaml::UIElement::PointerPressedEvent, ref new xaml_input::PointerEventHandler(
                [capturePressedPointer](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
                {
                    if (*capturePressedPointer)
                    {
                        safe_cast<xaml::UIElement^>(sender)->CapturePointer(args->Pointer);
                    }
                }), true);

            // The Hyperlinks and the text selection mark pointer events as handled.
            root->AddHandler(xaml::UIElement::PointerMovedEvent, ref new xaml_input::PointerEventHandler(
                [movedToTarget, moveTarget](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
                {
                    // Injection rounds the position to whole pixels, and the mouse can end up one pixel next to that.
                    const auto position = args->GetCurrentPoint(nullptr)->Position;
                    if (std::abs(position.X - moveTarget->X) <= 3.0f && std::abs(position.Y - moveTarget->Y) <= 3.0f)
                    {
                        movedToTarget->Set();
                    }
                }), true);
            root->AddHandler(xaml::UIElement::PointerPressedEvent, ref new xaml_input::PointerEventHandler(
                [pointerPressed](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { pointerPressed->Set(); }), true);
            root->AddHandler(xaml::UIElement::PointerReleasedEvent, ref new xaml_input::PointerEventHandler(
                [pointerReleased](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { pointerReleased->Set(); }), true);

            TestServices::WindowHelper->WindowContent = root;
        });
        auto removeColorsOnExit = wil::scope_exit([colors]()
        {
            try
            {
                RunOnUIThread([colors]()
                {
                    unsigned int index = 0;
                    auto merged = xaml::Application::Current->Resources->MergedDictionaries;
                    if (colors && merged->IndexOf(colors, &index))
                    {
                        merged->RemoveAt(index);
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the Hyperlink colors failed.");
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        wf::Point pointA{}, pointB{}, pointGap{}, pointUnselectable{};
        RunOnUIThread([&]()
        {
            pointA = MiddleInWindow(richTextBlock, linkA->ContentStart, linkA->ContentEnd);
            pointB = MiddleInWindow(richTextBlock, linkB->ContentStart, linkB->ContentEnd);
            pointGap = MiddleInWindow(richTextBlock, At(gap->ContentStart, 3), At(gap->ContentStart, 8));
            auto unselectableStart = safe_cast<xaml_docs::Paragraph^>(unselectable->Blocks->GetAt(0))->ContentStart;
            pointUnselectable = MiddleInWindow(unselectable, At(unselectableStart, 0), At(unselectableStart, 3));
            LOG_OUTPUT(L"A at %f,%f; B at %f,%f; plain text at %f,%f", pointA.X, pointA.Y, pointB.X, pointB.Y, pointGap.X, pointGap.Y);
            VERIFY_IS_TRUE(AreSameColor(normal, linkA->Foreground));
            VERIFY_IS_TRUE(AreSameColor(normal, linkB->Foreground));
        });

        const auto moveMouse = [&](wf::Point point)
        {
            RunOnUIThread([&]()
            {
                *moveTarget = point;
                movedToTarget->Reset();
            });
            TestServices::InputHelper->MoveMouse(point);
            movedToTarget->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        };
        const auto waitForRelease = [&]()
        {
            pointerReleased->WaitForDefault();
            pointerReleased->Reset();
            TestServices::WindowHelper->WaitForIdle();
        };

        LOG_OUTPUT(L"Hovering a Hyperlink shows its pointer-over brush; moving on to plain text restores the normal brush.");
        moveMouse(pointUnselectable);
        moveMouse(pointA);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameColor(pointerOver, linkA->Foreground));
            VERIFY_IS_TRUE(AreSameColor(normal, linkB->Foreground));
        });
        moveMouse(pointGap);
        RunOnUIThread([&]() { VERIFY_IS_TRUE(AreSameColor(normal, linkA->Foreground)); });

        LOG_OUTPUT(L"A click on plain text after leaving a Hyperlink does not click it.");
        TestServices::InputHelper->LeftMouseClick(pointGap);
        waitForRelease();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, clicksA->TimesFired());
            VERIFY_IS_TRUE(AreSameColor(normal, linkA->Foreground));
        });

        LOG_OUTPUT(L"Pressing a Hyperlink shows its pressed brush.");
        auto buttonDown = std::make_shared<bool>(false);
        auto releaseButtonOnExit = wil::scope_exit([buttonDown, pointGap]()
        {
            if (*buttonDown)
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(pointGap, MouseButton::Left);
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: releasing the mouse button failed.");
                }
            }
        });
        RunOnUIThread([&]()
        {
            *capturePressedPointer = true;
            pointerPressed->Reset();
        });
        *buttonDown = true;
        TestServices::InputHelper->MouseButtonDown(pointA, MouseButton::Left);
        pointerPressed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            *capturePressedPointer = false;
            VERIFY_IS_TRUE(AreSameColor(pressed, linkA->Foreground));
            VERIFY_IS_NOT_NULL(richTextBlock->PointerCaptures);
            VERIFY_ARE_EQUAL(1u, richTextBlock->PointerCaptures->Size);
        });

        LOG_OUTPUT(L"Dragging onto the other Hyperlink resets the pressed one and shows pointer-over on the other.");
        moveMouse(pointB);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(AreSameColor(normal, linkA->Foreground));
            VERIFY_IS_TRUE(AreSameColor(pointerOver, linkB->Foreground));

            LOG_OUTPUT(L"Losing the pointer capture restores the normal brush.");
            captureLost->Reset();
            richTextBlock->ReleasePointerCaptures();
        });
        captureLost->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, captureLost->TimesFired());
            VERIFY_IS_TRUE(AreSameColor(normal, linkA->Foreground));
            VERIFY_IS_TRUE(AreSameColor(normal, linkB->Foreground));
        });

        LOG_OUTPUT(L"Releasing over plain text clicks neither Hyperlink.");
        TestServices::InputHelper->MouseButtonUp(pointGap, MouseButton::Left);
        *buttonDown = false;
        waitForRelease();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, clicksA->TimesFired());
            VERIFY_ARE_EQUAL(0, clicksB->TimesFired());
            VERIFY_IS_TRUE(AreSameColor(normal, linkB->Foreground));
        });

        LOG_OUTPUT(L"A press and release on the same Hyperlink clicks it once.");
        TestServices::InputHelper->LeftMouseClick(pointA);
        waitForRelease();
        clicksA->WaitForDefault();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, clicksA->TimesFired());
            VERIFY_ARE_EQUAL(0, clicksB->TimesFired());
        });

        LOG_OUTPUT(L"A click on a RichTextBlock without selection selects nothing.");
        moveMouse(pointUnselectable);
        TestServices::InputHelper->LeftMouseClick(pointUnselectable);
        waitForRelease();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(IsNullOrEmpty(unselectable->SelectedText));
            VERIFY_IS_NULL(unselectable->SelectionStart);

            richTextBlock = nullptr;
            unselectable = nullptr;
            linkA = nullptr;
            linkB = nullptr;
            gap = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyMouseTapAndDoubleClickOnLinkedRichTextBlock()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        auto doubleTapped = std::make_shared<Event>();
        xaml_input::DoubleTappedEventHandler^ doubleTappedHandler = nullptr;

        RunOnUIThread([&]()
        {
            auto root = CreateTopLeftPanel();
            richTextBlock = CreateRichTextBlock(300, 20);
            richTextBlock->LineHeight = 30;
            richTextBlock->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            richTextBlock->Height = 60;
            AppendParagraph(richTextBlock, L"Lorem ipsum dolor sit amet consectetur adipiscing elit sed do eiusmod tempor incididunt ut labore et dolore magna aliqua");
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 300;
            overflow->Height = 200;
            richTextBlock->OverflowContentTarget = overflow;
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            // The selection handles the double tap, so listen with handledEventsToo.
            doubleTappedHandler = ref new xaml_input::DoubleTappedEventHandler(
                [doubleTapped](Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^) { doubleTapped->Set(); });
            richTextBlock->AddHandler(xaml::UIElement::DoubleTappedEvent, doubleTappedHandler, true);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        wf::Point lorem{}, ipsum{};
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(richTextBlock->HasOverflowContent);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(richTextBlock, overflow->ContentSource));
            auto start = TextStart(richTextBlock, 0);
            lorem = MiddleInWindow(richTextBlock, At(start, 0), At(start, 5));
            ipsum = MiddleInWindow(richTextBlock, At(start, 6), At(start, 11));
            richTextBlock->Select(At(start, 12), At(start, 17));
            VerifyText(L"dolor", richTextBlock->SelectedText);
        });

        LOG_OUTPUT(L"A click on text collapses the selection.");
        TestServices::InputHelper->MoveMouse(ipsum);
        TestServices::InputHelper->LeftMouseClick(ipsum);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(IsNullOrEmpty(richTextBlock->SelectedText));
            VERIFY_ARE_EQUAL(0, doubleTapped->TimesFired());
        });

        LOG_OUTPUT(L"A double-click selects the clicked word.");
        TestServices::InputHelper->MoveMouse(lorem);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(lorem);
        TestServices::InputHelper->LeftMouseClick(lorem);
        doubleTapped->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(std::wstring(L"Lorem"), TrimEnd(richTextBlock->SelectedText));
            VERIFY_IS_NOT_NULL(richTextBlock->SelectionStart);
            VERIFY_ARE_EQUAL(TextStart(richTextBlock, 0)->Offset, richTextBlock->SelectionStart->Offset);

            richTextBlock->RemoveHandler(xaml::UIElement::DoubleTappedEvent, doubleTappedHandler);
            doubleTappedHandler = nullptr;
            richTextBlock = nullptr;
            overflow = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyForegroundColorAnimationOnRichTextBlock()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_media::SolidColorBrush^ brush = nullptr;
        xaml_animation::Storyboard^ storyboard = nullptr;
        auto completed = std::make_shared<Event>();
        auto completedRegistration = CreateSafeEventRegistration(xaml_animation::Storyboard, Completed);
        float unselectedX = 0;

        RunOnUIThread([&]()
        {
            auto root = CreateTopLeftPanel();
            richTextBlock = CreateRichTextBlock(300, 20);
            brush = ref new xaml_media::SolidColorBrush(mu::Colors::Red);
            richTextBlock->Foreground = brush;
            AppendParagraph(richTextBlock, L"Animated foreground");
            root->Children->Append(richTextBlock);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto start = TextStart(richTextBlock, 0);
            richTextBlock->Select(At(start, 0), At(start, 8));
            VerifyText(L"Animated", richTextBlock->SelectedText);

            auto animation = ref new xaml_animation::ColorAnimation();
            animation->From = mu::Colors::Red;
            animation->To = mu::Colors::Blue;
            wf::TimeSpan duration;
            duration.Duration = 2000000; // 200 ms
            animation->Duration = xaml::DurationHelper::FromTimeSpan(duration);
            xaml_animation::Storyboard::SetTarget(animation, brush);
            xaml_animation::Storyboard::SetTargetProperty(animation, L"Color");
            storyboard = ref new xaml_animation::Storyboard();
            storyboard->Children->Append(animation);
            completedRegistration.Attach(storyboard, [completed]() { completed->Set(); });
            storyboard->Begin();
            storyboard->Pause();
            wf::TimeSpan half;
            half.Duration = 1000000; // 100 ms
            storyboard->Seek(half);
            unselectedX = At(start, 9)->GetCharacterRect(xaml_docs::LogicalDirection::Forward).X;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Paused half way through the linear animation, the unselected text renders with the animated brush: about half
        // red and half blue (the core of a glyph is opaque, so its channels are not reduced by anti-aliasing).
        const uint32_t halfway = CaptureStrongestPixel(richTextBlock, unselectedX);
        VERIFY_ARE_EQUAL(0xFFu, halfway >> 24);
        VERIFY_IS_TRUE(((halfway >> 16) & 0xFF) >= 0x60 && ((halfway >> 16) & 0xFF) <= 0xA0);
        VERIFY_IS_TRUE((halfway & 0xFF) >= 0x60 && (halfway & 0xFF) <= 0xA0);

        RunOnUIThread([&]() { storyboard->Resume(); });
        completed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        const uint32_t done = CaptureStrongestPixel(richTextBlock, unselectedX);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(done >> 24, 0x80u);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(done & 0xFF, 0x80u);
        VERIFY_IS_LESS_THAN_OR_EQUAL((done >> 16) & 0xFF, 0x30u);

        RECT textOnScreen{};
        wf::Point awayFromText{};
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, completed->TimesFired());
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(brush, richTextBlock->Foreground));
            VERIFY_IS_TRUE(AreSameColor(mu::Colors::Blue, brush));
            VerifyText(L"Animated", richTextBlock->SelectedText);

            storyboard->Stop();
            storyboard = nullptr;

            // Screen rectangle of the unselected text.
            auto transform = richTextBlock->TransformToVisual(nullptr);
            const auto topLeft = transform->TransformPoint(wf::Point(unselectedX, 0));
            const auto bottomRight = transform->TransformPoint(wf::Point(static_cast<float>(richTextBlock->ActualWidth), static_cast<float>(richTextBlock->ActualHeight)));
            const double scale = richTextBlock->XamlRoot->RasterizationScale;
            POINT origin{};
            VERIFY_IS_TRUE(!!::ClientToScreen(reinterpret_cast<HWND>(TestServices::WindowHelper->GetElementInputWindow(richTextBlock)), &origin));
            textOnScreen = { origin.x + static_cast<LONG>(std::ceil(topLeft.X * scale)), origin.y + static_cast<LONG>(std::ceil(topLeft.Y * scale)),
                origin.x + static_cast<LONG>(bottomRight.X * scale), origin.y + static_cast<LONG>(bottomRight.Y * scale) };
            awayFromText = wf::Point(bottomRight.X, bottomRight.Y + 100);
        });
        EnsureForegroundWindow();
        TestServices::InputHelper->MoveMouse(awayFromText);
        TestServices::WindowHelper->WaitForIdle();

        // Positive control: after Stop the text is back to the brush's local red on screen.
        const uint32_t beforeRun = CaptureMostSaturatedScreenPixel(textOnScreen);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(beforeRun >> 16, 0xC0u);
        VERIFY_IS_LESS_THAN_OR_EQUAL(beforeRun & 0xFF, 0x40u);

        // While a 2 s animation RUNS (no pause, seek or layout change), the brush animates the text on screen without
        // a re-render: 600 ms later the red channel has dropped by about 0x4C. A brush baked at its last render keeps it.
        xaml_animation::Storyboard^ running = nullptr;
        auto stopOnExit = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { if (running) { running->Stop(); running = nullptr; } }); } catch (...) {}
        });
        RunOnUIThread([&]()
        {
            auto animation = ref new xaml_animation::ColorAnimation();
            animation->From = mu::Colors::Red;
            animation->To = mu::Colors::Blue;
            wf::TimeSpan duration;
            duration.Duration = 20000000; // 2 s
            animation->Duration = xaml::DurationHelper::FromTimeSpan(duration);
            xaml_animation::Storyboard::SetTarget(animation, brush);
            xaml_animation::Storyboard::SetTargetProperty(animation, L"Color");
            running = ref new xaml_animation::Storyboard();
            running->Children->Append(animation);
            running->Begin();
        });
        ::Sleep(500);
        const uint32_t early = CaptureMostSaturatedScreenPixel(textOnScreen);
        ::Sleep(600);
        const uint32_t later = CaptureMostSaturatedScreenPixel(textOnScreen);
        LOG_OUTPUT(L"Red channel while running: 0x%02X -> 0x%02X", early >> 16, later >> 16);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(static_cast<int>(early >> 16) - static_cast<int>(later >> 16), 0x30);
        VERIFY_IS_GREATER_THAN(later & 0xFF, early & 0xFF);

        RunOnUIThread([&]()
        {
            running->Stop();
            running = nullptr;
            richTextBlock = nullptr;
            brush = nullptr;
        });
    }

    void RichTextBlockCoverageIntegrationTests::VerifyCharacterRectsAcrossOverflowChain()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::RichTextBlockOverflow^ lastOverflow = nullptr;
        RunOnUIThread([&]()
        {
            auto root = CreateTopLeftPanel();
            richTextBlock = CreateRichTextBlock(300, 14);
            UseFixedLineHeight(richTextBlock);
            richTextBlock->Height = 40;
            for (int i = 0; i < 6; i++)
            {
                AppendParagraph(richTextBlock, Numbered(L"Line", i));
            }
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 300;
            overflow->Height = 40;
            lastOverflow = ref new xaml_controls::RichTextBlockOverflow();
            lastOverflow->Width = 300;
            lastOverflow->Height = 200;
            richTextBlock->OverflowContentTarget = overflow;
            overflow->OverflowContentTarget = lastOverflow;
            root->Children->Append(richTextBlock);
            root->Children->Append(overflow);
            root->Children->Append(lastOverflow);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(overflow->HasOverflowContent);
            // Lines 0-1 are displayed by the RichTextBlock, lines 2-3 by the first overflow and lines 4-5 by the second
            // one; each line box is 20 px high.
            Platform::Object^ const displayedBy[] = { richTextBlock, richTextBlock, overflow, overflow, lastOverflow, lastOverflow };
            const float expectedTop[] = { 0, 20, 0, 20, 0, 20 };
            float firstX = 0;
            for (unsigned int i = 0; i < 6; i++)
            {
                auto position = At(TextStart(richTextBlock, i), 1);
                auto rect = position->GetCharacterRect(xaml_docs::LogicalDirection::Forward);
                LOG_OUTPUT(L"Line %u: %f,%f height %f", i, rect.X, rect.Y, rect.Height);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(displayedBy[i], position->VisualParent));
                VerifyAreClose(20, rect.Height, L"Character height");
                VerifyAreClose(expectedTop[i], rect.Y, L"Character top");
                if (i == 0)
                {
                    firstX = rect.X;
                    VERIFY_IS_GREATER_THAN(firstX, 0.0f);
                }
                VerifyAreClose(firstX, rect.X, L"Same character offset in every line");
            }

            richTextBlock = nullptr;
            overflow = nullptr;
            lastOverflow = nullptr;
        });
    }

} } } } } }
