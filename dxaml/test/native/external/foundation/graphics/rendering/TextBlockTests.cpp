// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBlockTests.h"
#include <AutomationClient\AutomationClientManager.h>
#include <AutomationClient\AutomationEventHandler.h>
#include <XamlTailored.h>
#include <TestEvent.h>
#include "FileLoader.h"
#include "TestCleanupWrapper.h"
#include <RuntimeEnabledFeatureOverride.h>
#include <CustomSystemFontCollectionOverride.h>
#include <SafeEventRegistration.h>
#include <UIAutomationCore.h>
#include <WUCRenderingScopeGuard.h>
#include <ChangeDPI.h>
#include <TestComparisonGuards.h>

using namespace ::Windows::UI;
using namespace Microsoft::UI::Text;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Controls::Primitives;
using namespace Microsoft::UI::Xaml::Documents;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Automation::Peers;

using namespace test_infra;
using namespace MockDComp;
using namespace ::Windows::Storage::Streams;

#ifndef E_NOT_SUPPORTED
#define E_NOT_SUPPORTED                  _HRESULT_TYPEDEF_(0x80131515L)
#endif

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics {


        namespace
        {
            struct CapturedPixels
            {
                std::vector<uint32_t> pixels; // BGRA, premultiplied
                int width = 0;
                int height = 0;

                uint32_t At(int x, int y) const
                {
                    return pixels[static_cast<size_t>(y) * width + x];
                }
            };

            struct CaptureState
            {
                Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
                IBuffer^ buffer = nullptr;
                bool rendered = false;
            };

            CapturedPixels CaptureElement(UIElement^ element)
            {
                auto state = std::make_shared<CaptureState>();
                auto renderedEvent = std::make_shared<Event>();
                auto pixelsEvent = std::make_shared<Event>();

                RunOnUIThread([&]()
                {
                    state->bitmap = ref new Microsoft::UI::Xaml::Media::Imaging::RenderTargetBitmap();
                    auto renderOperation = state->bitmap->RenderAsync(element);
                    renderOperation->Completed = ref new wf::AsyncActionCompletedHandler(
                        [state, renderedEvent](wf::IAsyncAction^, wf::AsyncStatus status)
                        {
                            state->rendered = (status == wf::AsyncStatus::Completed);
                            renderedEvent->Set();
                        });
                });
                renderedEvent->WaitForDefault();
                VERIFY_IS_TRUE(state->rendered);

                RunOnUIThread([&]()
                {
                    auto pixelsOperation = state->bitmap->GetPixelsAsync();
                    pixelsOperation->Completed = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
                        [state, pixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus status)
                        {
                            if (status == wf::AsyncStatus::Completed)
                            {
                                state->buffer = operation->GetResults();
                            }
                            pixelsEvent->Set();
                        });
                });
                pixelsEvent->WaitForDefault();

                CapturedPixels captured;
                RunOnUIThread([&]()
                {
                    VERIFY_IS_NOT_NULL(state->buffer);
                    captured.width = state->bitmap->PixelWidth;
                    captured.height = state->bitmap->PixelHeight;
                    VERIFY_ARE_EQUAL(static_cast<unsigned int>(captured.width * captured.height * 4), state->buffer->Length);

                    auto bytes = ref new Platform::Array<byte>(state->buffer->Length);
                    DataReader::FromBuffer(state->buffer)->ReadBytes(bytes);
                    captured.pixels.resize(bytes->Length / 4);
                    for (unsigned int i = 0; i < bytes->Length; i += 4)
                    {
                        captured.pixels[i / 4] = (bytes[i + 3] << 24) | (bytes[i + 2] << 16) | (bytes[i + 1] << 8) | bytes[i];
                    }
                    state->bitmap = nullptr;
                    state->buffer = nullptr;
                });
                return captured;
            }
        }

        Platform::String^ TextBlockTests::GetResourcesPath() const
        {
            return GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\rendering\\";
        }
        bool TextBlockTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool TextBlockTests::TestSetup()
        {
            test_infra::TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool TextBlockTests::TestCleanup()
        {
            test_infra::TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        //------------------------------------------------------------------------
        // Test case: Renders a few TextBlocks that are using DWriteTextLayout.
        //------------------------------------------------------------------------
        void TextBlockTests::RenderFastPathTextBlocksWUCFull()
        {
            DCompValidationHelper(L"TextBlockFastPathTests.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly, 1.0f, DCompRendering::WUCCompleteSynchronousCompTree);
        }

        void TextBlockTests::RenderFastPathTextBlocksWUCFullWithDebugDevice()
        {
            RuntimeEnabledFeatureOverride featureUseDebugD3DDevice(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableDebugD3DDevice, true);
            DCompValidationHelper(L"TextBlockFastPathTests.xaml", 1.0f, MockDComp::SurfaceComparison::NoComparison, 1.0f, DCompRendering::WUCCompleteSynchronousCompTree);
        }

        //------------------------------------------------------------------------
        // Test case: test deferred InlineCollection creation.
        //------------------------------------------------------------------------
        void TextBlockTests::TestTextBlockFlyWeightInlineCollection()
        {
            TestCleanupWrapper cleanup;

            Platform::String ^textString = "Hello world this is a TextBlock!";
            Grid^ rootGrid = nullptr;
            TextBlock^ tb = nullptr;

            RunOnUIThread([&]()
            {
                rootGrid = ref new Grid;
                TestServices::WindowHelper->WindowContent = rootGrid;
            });
            TestServices::WindowHelper->WaitForIdle();

            // All TextBlocks rendered should be in green color, that means they are using DWriteTextLayout for measure/arrange.
            RuntimeEnabledFeatureOverride featureDrawDWriteTextLayoutInGreen(RuntimeFeatureBehavior::RuntimeEnabledFeature::DrawDWriteTextLayoutInGreen, true);

            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            RunOnUIThread([&]()
            {
                StackPanel^ stackPanel = ref new StackPanel();
                tb = ref new TextBlock();
                tb->FontFamily = ref new FontFamily("Segoe UI");
                tb->Text = textString;
                stackPanel->Children->Append(tb);
                rootGrid->Children->Append(stackPanel);
            });

            TestServices::WindowHelper->WaitForIdle();

            // TextBlocks should have no inlines so far.
            TestServices::Utilities->VerifyUIElementTree(L"Initial");

            RunOnUIThread([&]()
            {
                VERIFY_IS_NOT_NULL(tb->Inlines, L"The InlineCollection should be created on demand");
                VERIFY_ARE_EQUAL(tb->Inlines->Size, (unsigned int)1, L"One Run should have been added to the InlineCollection");
            });
            TestServices::WindowHelper->WaitForIdle();

            // TextBlocks should have inlines.
            TestServices::Utilities->VerifyUIElementTree(L"Created");
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(tb->Text == textString);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        //------------------------------------------------------------------------
        // Test case: test  LineStackingStrategies/LineHeight/TextLineBounds
        //------------------------------------------------------------------------
        void TextBlockTests::TestTextBlockLineStackingStrategies()
        {
            DCompValidationHelper(L"TextBlockLineStackingStrategies.xaml", 1.0f, MockDComp::SurfaceComparison::NoComparison);
        }

        //------------------------------------------------------------------------
        // Test case: test TextLineBounds on the fast path.
        //------------------------------------------------------------------------
        void TextBlockTests::TestTextLineBounds()
        {
            DCompValidationHelper(L"TextBlockTextLineBounds.xaml", 1.0f, MockDComp::SurfaceComparison::NoComparison);
        }


        void TextBlockTests::MaxLineLongWords()
        {
            DCompValidationHelper(L"MaxLineCompat.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly);
        }

        void TextBlockTests::TextDecorations()
        {
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = nullptr;
            });

            // All TextBlocks rendered should be in green color, that means they are using DWriteTextLayout for measure/arrange.
            RuntimeEnabledFeatureOverride featureDrawDWriteTextLayoutInGreen(RuntimeFeatureBehavior::RuntimeEnabledFeature::DrawDWriteTextLayoutInGreen, true);

            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + L"TextDecorations.xaml"));
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                TextBlock^ tb = safe_cast<TextBlock^>(root->FindName(L"mytb"));
                VERIFY_IS_NOT_NULL(tb);
                RichTextBlock^rtb = safe_cast<RichTextBlock^>(root->FindName(L"myrtb"));
                VERIFY_IS_NOT_NULL(rtb);
                tb->TextDecorations = wut::TextDecorations::Strikethrough;
                rtb->TextDecorations = wut::TextDecorations::Strikethrough | wut::TextDecorations::Underline;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::ChangeTextDecorations()
        {
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = nullptr;
            });

            // All TextBlocks rendered should be in green color, that means they are using DWriteTextLayout for measure/arrange.
            RuntimeEnabledFeatureOverride featureDrawDWriteTextLayoutInGreen(RuntimeFeatureBehavior::RuntimeEnabledFeature::DrawDWriteTextLayoutInGreen, true);

            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            TextBlock^ tb;
            TextBlock^ tb2;
            RichTextBlock^ rtb;

            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock x:Name='mytb' Text='12TextBlock' FontSize='30'/>"
                    L"  <TextBlock x:Name='mytbSlowPath' Text='12TextBlock' FontSize='30' Language='ar-sa'/>" // Language='ar-sa' will put it on the slow path
                    L"  <RichTextBlock x:Name='myrtb'><Paragraph><Run Text='13Some text in RTB'/><Run Text='Text in a Run' FontSize='30' /><Run Text='Some text in RTB'/></Paragraph></RichTextBlock>"
                    L"</StackPanel>"));

                tb = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                tb2 = safe_cast<TextBlock^>(rootPanel->FindName(L"mytbSlowPath"));
                rtb = safe_cast<RichTextBlock^>(rootPanel->FindName(L"myrtb"));
                VERIFY_IS_NOT_NULL(tb);
                VERIFY_IS_NOT_NULL(rtb);
                tb->TextDecorations = wut::TextDecorations::Strikethrough;
                tb2->TextDecorations = wut::TextDecorations::Strikethrough;
                rtb->TextDecorations = wut::TextDecorations::Strikethrough;

                TestServices::WindowHelper->WindowContent = rootPanel;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"st");
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Removing Strikethrough TextDecorations and ensuring the textblocks re-rendered.");
            RunOnUIThread([&]()
            {
                tb->TextDecorations = wut::TextDecorations::None;
                tb2->TextDecorations = wut::TextDecorations::None;
                rtb->TextDecorations = wut::TextDecorations::None;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"none");
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Adding Underline TextDecorations and ensuring the textblocks re-rendered.");
            RunOnUIThread([&]()
            {
                tb->TextDecorations = wut::TextDecorations::Underline;
                tb2->TextDecorations = wut::TextDecorations::Underline;
                rtb->TextDecorations = wut::TextDecorations::Underline;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"ul");
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Removing Underline TextDecorations and ensuring the textblocks re-rendered.");
            RunOnUIThread([&]()
            {
                tb->TextDecorations = wut::TextDecorations::None;
                tb2->TextDecorations = wut::TextDecorations::None;
                rtb->TextDecorations = wut::TextDecorations::None;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"none");
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Adding Underline TextDecorations and ensuring the textblocks re-rendered.");
            RunOnUIThread([&]()
            {
                tb->TextDecorations = wut::TextDecorations::Underline;
                tb2->TextDecorations = wut::TextDecorations::Underline;
                rtb->TextDecorations = wut::TextDecorations::Underline;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"ul");
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Adding Strikethrough TextDecorations as well and ensuring the textblocks re-rendered.");
            RunOnUIThread([&]()
            {
                tb->TextDecorations = wut::TextDecorations::Strikethrough | wut::TextDecorations::Underline;
                tb2->TextDecorations = wut::TextDecorations::Strikethrough | wut::TextDecorations::Underline;
                rtb->TextDecorations = wut::TextDecorations::Strikethrough | wut::TextDecorations::Underline;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"stul");
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Removing Underline TextDecorations and ensuring the textblocks re-rendered back at original Strikethrough state.");
            RunOnUIThread([&]()
            {
                tb->TextDecorations = wut::TextDecorations::Strikethrough;
                tb2->TextDecorations = wut::TextDecorations::Strikethrough;
                rtb->TextDecorations = wut::TextDecorations::Strikethrough;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"st");
            TestServices::WindowHelper->WaitForIdle();
        }

        //------------------------------------------------------------------------
        // Test case: test fast path Padding.
        //------------------------------------------------------------------------
        void TextBlockTests::FastPathTextBlockPadding()
        {
            DCompValidationHelper(L"TextBlockPaddingTests.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly);
        }

        void TextBlockTests::FastPathTextBlockPaddingWUCFull()
        {
            DCompValidationHelper(L"TextBlockPaddingTests.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly, 1.0f, DCompRendering::WUCCompleteSynchronousCompTree);
        }

        //------------------------------------------------------------------------
        // Test case: test languages that could require number substitution is on the slow path.
        //------------------------------------------------------------------------
        void TextBlockTests::NumberSubstitutionTest()
        {
            DCompValidationHelper(L"NumberSubstitutionTests.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly);
        }

        //------------------------------------------------------------------------
        // Test case: test fast path with high dpi.
        //------------------------------------------------------------------------
        void TextBlockTests::PlateauScaleTestWUCFull()
        {
            DCompValidationHelper(L"SimpleTextBlock.xaml", 1.8f, MockDComp::SurfaceComparison::ReferencedOnly, 1.0f, DCompRendering::WUCCompleteSynchronousCompTree);
        }

        //------------------------------------------------------------------------
        // Test case: test fast path with high dpi.
        //------------------------------------------------------------------------
        void TextBlockTests::GridLayoutTest()
        {
            DCompValidationHelper(L"TextBlockInGrid.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly);
        }

        //------------------------------------------------------------------------
        // Test case: basic TextPointer test.
        //------------------------------------------------------------------------
        void TextBlockTests::TextPointerTest()
        {
            TestCleanupWrapper cleanup;
            TextBlock^ tb = nullptr;
            TextPointer^ tp = nullptr;
            RunOnUIThread([&]()
             {
                 tb = ref new TextBlock();
                 tb->Text = "Hello world this is a TextBlock!";
                 tp = tb->ContentStart;
                 // Deferred creates an inline collection, and it should have the text.
                 tp = tp->GetPositionAtOffset(1,LogicalDirection::Forward);
                 VERIFY_IS_NOT_NULL(tp, L"TextPointer should be able to move forward without problem");
             });
        }

        //------------------------------------------------------------------------
        // Test case: verify the AcutalWidth and AcutalHeight are including Padding
        //------------------------------------------------------------------------
        void TextBlockTests::ActualSizeIncludePadding()
        {
            TestCleanupWrapper cleanup;

            Grid^ rootGrid = nullptr;
            TextBlock^ tb = nullptr;

            RunOnUIThread([&]()
            {
                rootGrid = ref new Grid;
                TestServices::WindowHelper->WindowContent = rootGrid;
            });
            TestServices::WindowHelper->WaitForIdle();

            // All TextBlocks rendered should be in green color, that means they are using DWriteTextLayout for measure/arrange.
            RuntimeEnabledFeatureOverride featureDrawDWriteTextLayoutInGreen(RuntimeFeatureBehavior::RuntimeEnabledFeature::DrawDWriteTextLayoutInGreen, true);

            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            RunOnUIThread([&]()
            {
                StackPanel^ stackPanel = ref new StackPanel();
                tb = ref new TextBlock();
                tb->FontSize = 80;
                tb->Padding =  xaml::Thickness({0, 20, 0, 20});
                tb->Text = "Hello";
                stackPanel->Children->Append(tb);
                rootGrid->Children->Append(stackPanel);
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(floor(tb->ActualHeight), 146.0f);
            });
        }

        //------------------------------------------------------------------------
        // Test case: verify empty TextBlock layout.
        //------------------------------------------------------------------------
        void TextBlockTests::EmptyTextBlockMeasure()
        {
            TestCleanupWrapper cleanup;

            TextBlock^ fastPathTB = nullptr;
            TextBlock^ slowPathTB = nullptr;

            RunOnUIThread([&]()
            {
                fastPathTB = ref new TextBlock(); //Create an empty fast path TextBlock here.
                slowPathTB = ref new TextBlock(); //Create an empty slow path TextBlock here.
                slowPathTB->CharacterSpacing = 1; // Trigger the slow path.
                fastPathTB->UseLayoutRounding = false;
                slowPathTB->UseLayoutRounding = false;

                fastPathTB->FontSize = 80;
                slowPathTB->FontSize = 80;

                fastPathTB->Padding =  xaml::Thickness({0, 20, 0, 20});
                slowPathTB->Padding =  xaml::Thickness({0, 20, 0, 20});

                VERIFY_ARE_EQUAL(fastPathTB->ActualHeight, 0.0f); // Before this TextBlock is measured, it should return 0 height..
                VERIFY_ARE_EQUAL(slowPathTB->ActualHeight, 0.0f); // Before this TextBlock is measured, it should return 0 height..

                VERIFY_ARE_EQUAL(fastPathTB->ActualWidth, 0.0f); // Before this TextBlock is measured, it should return 0 width..
                VERIFY_ARE_EQUAL(slowPathTB->ActualWidth, 0.0f); // Before this TextBlock is measured, it should return 0 width..

                fastPathTB->Measure(wf::Size(500.0f, 500.0f)); // Now measure the empty TextBlock.
                slowPathTB->Measure(wf::Size(500.0f, 500.0f)); // Now measure the empty TextBlock.

                VERIFY_ARE_EQUAL(fastPathTB->DesiredSize.Width, 0.0f); // Desired width after measure is still 0.
                VERIFY_ARE_EQUAL(slowPathTB->DesiredSize.Width, 0.0f); // Desired width after measure is still 0.

                VERIFY_ARE_EQUAL(fastPathTB->ActualWidth, fastPathTB->DesiredSize.Width); // ActualWidth == DesiredSize.Width
                VERIFY_ARE_EQUAL(slowPathTB->ActualWidth, slowPathTB->DesiredSize.Width); // ActualWidth == DesiredSize.Width

                VERIFY_ARE_EQUAL(floor(fastPathTB->DesiredSize.Height), 146.0f); // Desired height is the line height + padding.
                VERIFY_ARE_EQUAL(floor(slowPathTB->DesiredSize.Height), 146.0f); // Desired height is the line height + padding.

                VERIFY_ARE_EQUAL(floor(fastPathTB->ActualHeight), floor(fastPathTB->DesiredSize.Height)); //ActualHeight == DesiredSize.Height(Rounded).
                VERIFY_ARE_EQUAL(floor(slowPathTB->ActualHeight), floor(slowPathTB->DesiredSize.Height)); //ActualHeight == DesiredSize.Height(Rounded).
                // Set Text and re-measure.
                fastPathTB->Text = "Hello";
                slowPathTB->Text = "Hello";

                fastPathTB->Measure(wf::Size(500.0f, 500.0f)); // Now measure the empty TextBlock.
                slowPathTB->Measure(wf::Size(500.0f, 500.0f)); // Now measure the empty TextBlock.

                VERIFY_ARE_EQUAL(floor(fastPathTB->ActualHeight), 146.0f);
                VERIFY_ARE_EQUAL(floor(slowPathTB->ActualHeight), 146.0f);

                VERIFY_ARE_EQUAL(floor(fastPathTB->ActualWidth), 184.0f);
                VERIFY_ARE_EQUAL(floor(slowPathTB->ActualWidth), 184.0f);
            });
        }

        void TextBlockTests::HitTestEmptyTextBlock()
        {
            TestCleanupWrapper cleanup;

            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock x:Name='emptyTextBlock' IsTextSelectionEnabled='True' Width='100'/>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"emptyTextBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
                TestServices::WindowHelper->WindowContent = rootPanel;
            });

            TestServices::WindowHelper->WaitForIdle();
            wf::Point point;

            RunOnUIThread([&]() {
                auto height = textBlock->ActualHeight;

                 // Start with the point at the specified fraction into the element, and then
                // transform that to global coordinates.
                point.X = 0;
                point.Y = static_cast<float>(height * 0.5);

                auto transform = textBlock->TransformToVisual(nullptr);
                point = transform->TransformPoint(point);
            });

            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->Tap(point); // Hit-test, it should not crash.
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::HitTestTightBoundTextBlock()
        {
            TestCleanupWrapper cleanup;

            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"mytb";
            uiaInfo.m_AutomationID = L"mytb";
            uiaInfo.m_cType = UIA_TextControlTypeId;
            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock x:Name='mytb' Language='ar-sa' LineStackingStrategy='BaselineToBaseline'  TextLineBounds='Tight' FontSize='15' LineHeight='20' Text='A botched promotional campaign for Rhode Island that included a video that showed Reykjavik,' TextWrapping='Wrap' Width='200' Margin='16' FontFamily='Segoe UI'/>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                VERIFY_IS_NOT_NULL(textBlock);
                xaml_automation::AutomationProperties::SetName(textBlock, ref new Platform::String(uiaInfo.m_Name));
                TestServices::WindowHelper->WindowContent = rootPanel;
            });

            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
                wrl::ComPtr<IUIAutomationTextRange> spUIAutomationTextRange;
                wrl::ComPtr<IUIAutomationTextPattern> spTextPattern;
                AutoBSTR textFromTextRange;

                POINT point = { 0, 0 };
                auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
                VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());

                LogThrow_IfFailedWithMessage(spUIAutomationElement->GetCurrentPatternAs(UIA_TextPatternId, __uuidof(IUIAutomationTextPattern), &spTextPattern), L"TextIntegrationTests::VerifyRangeFromPoint: Failed in retreiving Text Pattern.");
                WEX::Common::Throw::IfNull(spTextPattern.Get(), L"TextIntegrationTests::VerifyRangeFromPoint: This TextBlock doesn't support Text Pattern which is required.");

                // Expansion test a line.
                int moved;
                VERIFY_SUCCEEDED(spTextPattern->RangeFromPoint(point, &spUIAutomationTextRange));
                VERIFY_IS_NOT_NULL(spUIAutomationTextRange.Get());
                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Line, 1, &moved));
                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Line, 1, &moved));
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"that included a video that ", textFromTextRange)); // The third line is expanded.
            });

            TestServices::WindowHelper->WaitForIdle();
        }


        void TextBlockTests::GetUIAAttributesFromEmptyTextRange()
        {
            TestCleanupWrapper cleanup;

            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"mytb";
            uiaInfo.m_AutomationID = L"mytb";
            uiaInfo.m_cType = UIA_TextControlTypeId;
            wrl::ComPtr<IUIAutomationTextRange> spUIAutomationTextRange;
            wrl::ComPtr<IUIAutomationTextPattern> spTextPattern;
            POINT point = { 0, 0 };
            AutoVariant varData;
            Platform::Object^ prop;

            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock x:Name='mytb' Text='' TextDecorations='Strikethrough'/>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                VERIFY_IS_NOT_NULL(textBlock);
                xaml_automation::AutomationProperties::SetName(textBlock, ref new Platform::String(uiaInfo.m_Name));
                TestServices::WindowHelper->WindowContent = rootPanel;
            });

            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
                auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
                VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());

                LogThrow_IfFailedWithMessage(spUIAutomationElement->GetCurrentPatternAs(UIA_TextPatternId, __uuidof(IUIAutomationTextPattern), &spTextPattern), L"TextIntegrationTests::VerifyRangeFromPoint: Failed in retreiving Text Pattern.");
                WEX::Common::Throw::IfNull(spTextPattern.Get(), L"TextIntegrationTests::VerifyRangeFromPoint: This TextBlock doesn't support Text Pattern which is required.");

                VERIFY_SUCCEEDED(spTextPattern->RangeFromPoint(point, &spUIAutomationTextRange));
                VERIFY_IS_NOT_NULL(spUIAutomationTextRange.Get());
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_IsReadOnlyAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_BOOL);
                VERIFY_IS_TRUE(varData.Storage()->boolVal == VARIANT_TRUE);

                RunOnUIThread([&]()
                {
                    textBlock->Text = "Hello"; // set the text to non-null.
                });
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_IsReadOnlyAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_BOOL);
                VERIFY_IS_TRUE(varData.Storage()->boolVal == VARIANT_TRUE);

                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_StrikethroughStyleAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_I4);
                VERIFY_ARE_EQUAL(varData.Storage()->lVal, TextDecorationLineStyle_Single);

                RunOnUIThread([&]()
                {
                    textBlock->Language = "ar-sa"; // put the textblock on the slow path.
                });
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_IsReadOnlyAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_BOOL);
                VERIFY_IS_TRUE(varData.Storage()->boolVal == VARIANT_TRUE);

                RunOnUIThread([&]()
                {
                    textBlock->Language = "en-us"; // put the textblock on the fast path.
                });
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_FontNameAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_BSTR);
                VERIFY_IS_TRUE(!wcscmp(L"Segoe UI", varData.Storage()->bstrVal));
            });

            TestServices::WindowHelper->WaitForIdle();

            // Verify for empty text ranges, getting attributes still return the correct values.
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                point = { 30, 10 };
                VERIFY_SUCCEEDED(spTextPattern->RangeFromPoint(point, &spUIAutomationTextRange)); // get the degenerate (empty) text range nearest the specified location
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_IsItalicAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_BOOL);
                VERIFY_IS_TRUE(varData.Storage()->boolVal == VARIANT_FALSE);
                RunOnUIThread([&]()
                {
                    textBlock->Language = "ar-sa"; // put the textblock on the slow.path.
                });
            });
            TestServices::WindowHelper->WaitForIdle();
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                point = { 30, 10 };
                VERIFY_SUCCEEDED(spTextPattern->RangeFromPoint(point, &spUIAutomationTextRange)); // get the degenerate (empty) text range nearest the specified location
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_IsItalicAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_BOOL);
                VERIFY_IS_TRUE(varData.Storage()->boolVal == VARIANT_FALSE);
            });

            // Insert an empty Run at the beginning of the InlineCollection. Set it to be Italic, then try to get the UIA_IsItalicAttributeId.
            RunOnUIThread([&]()
            {
                Run^ run = ref new Run();
                run->FontStyle = ::Windows::UI::Text::FontStyle::Italic;
                textBlock->Inlines->InsertAt(0,run);
            });
            TestServices::WindowHelper->WaitForIdle();
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                IUnknown* punkMixedAttributeValue = nullptr;
                VERIFY_SUCCEEDED(UiaGetReservedMixedAttributeValue(&punkMixedAttributeValue));
                VERIFY_SUCCEEDED(spTextPattern->get_DocumentRange(&spUIAutomationTextRange)); // get the document range.
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_IsItalicAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_UNKNOWN); // The range has mixed formats. MixedAttribute IUnknown is returned from CTextRangeAdapter::GetAttributeValue.
                VERIFY_ARE_EQUAL(varData.Storage()->punkVal, punkMixedAttributeValue);
            });

            // Set Italic on the second Run, Then try to get the UIA_IsItalicAttributeId.
            RunOnUIThread([&]()
            {
                auto run = textBlock->Inlines->GetAt(1);
                run->FontStyle = ::Windows::UI::Text::FontStyle::Italic;
            });
            TestServices::WindowHelper->WaitForIdle();
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                VERIFY_SUCCEEDED(spTextPattern->get_DocumentRange(&spUIAutomationTextRange)); // get the document range.
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetAttributeValue(UIA_IsItalicAttributeId, varData.ReleaseAndGetAddressOf()));
                VERIFY_ARE_EQUAL(varData.Storage()->vt, VT_BOOL);
                VERIFY_IS_TRUE(varData.Storage()->boolVal == VARIANT_TRUE); // Now both runs are Italic it should return true.
            });
        }

        void TextBlockTests::FindAttributeInTextRange()
        {
            // Enable failfast on stowed exception. FindAttribute is not implemented and therefore returns E_NOTIMPL,
            // causing a crash on some SKUs where failfast is enabled. We want to avoid the crash, not the error HRESULT.
            DebugSettings^ debugSettings;
            bool origFailFastOnErrors = false;
            RunOnUIThread([&]
            {
                debugSettings = Application::Current->DebugSettings;
                origFailFastOnErrors = debugSettings->FailFastOnErrors;
                debugSettings->FailFastOnErrors = true;
            });

            TestCleanupWrapper cleanup([&]()
            {
                if (debugSettings != nullptr)
                {
                    RunOnUIThread([&]
                    {
                        debugSettings->FailFastOnErrors = origFailFastOnErrors;
                    });
                }
                TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
            });

            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"mytb";
            uiaInfo.m_AutomationID = L"mytb";
            uiaInfo.m_cType = UIA_TextControlTypeId;
            wrl::ComPtr<IUIAutomationTextRange> spUIAutomationTextRange;
            wrl::ComPtr<IUIAutomationTextPattern> spTextPattern;
            wrl::ComPtr<IUIAutomationTextRange> spResultUIAutomationTextRange;
            AutoVariant varData;
            varData.Storage()->vt = VT_BOOL;
            varData.Storage()->boolVal = VARIANT_FALSE;

            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                    L"            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock x:Name='mytb' Text='' TextDecorations='Strikethrough'/>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                VERIFY_IS_NOT_NULL(textBlock);
                xaml_automation::AutomationProperties::SetName(textBlock, ref new Platform::String(uiaInfo.m_Name));
                TestServices::WindowHelper->WindowContent = rootPanel;
            });

            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
                auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
                VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());

                WEX::Common::Throw::IfFailed(spUIAutomationElement->GetCurrentPatternAs(UIA_TextPatternId, __uuidof(IUIAutomationTextPattern), &spTextPattern), 
                    L"TextIntegrationTests::FindAttributeInTextRange: Failed in retreiving Text Pattern.");
                WEX::Common::Throw::IfNull(spTextPattern.Get(), 
                    L"TextIntegrationTests::FindAttributeInTextRange: This TextBlock doesn't support Text Pattern which is required.");

                VERIFY_SUCCEEDED(spTextPattern->get_DocumentRange(&spUIAutomationTextRange));
                VERIFY_IS_NOT_NULL(spUIAutomationTextRange.Get());
                VERIFY_ARE_EQUAL(spUIAutomationTextRange->FindAttribute(UIA_IsReadOnlyAttributeId, varData.Get(), TRUE, &spResultUIAutomationTextRange), E_NOTIMPL);
            });
        }

        void TextBlockTests::FindTextInTextRange()
        {
            // Enable failfast on stowed exception. FindText is not implemented and therefore returns E_NOT_SUPPORTED,
            // causing a crash on some SKUs where failfast is enabled. We want to avoid the crash, not the error HRESULT.
            DebugSettings^ debugSettings;
            bool origFailFastOnErrors = false;
            RunOnUIThread([&]
            {
                debugSettings = Application::Current->DebugSettings;
                origFailFastOnErrors = debugSettings->FailFastOnErrors;
                debugSettings->FailFastOnErrors = true;
            });

            TestCleanupWrapper cleanup([&]()
            {
                if (debugSettings != nullptr)
                {
                    RunOnUIThread([&]
                    {
                        debugSettings->FailFastOnErrors = origFailFastOnErrors;
                    });
                }
                TestServices::WindowHelper->ResetWindowContentAndWaitForIdle();
            });

            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"mytb";
            uiaInfo.m_AutomationID = L"mytb";
            uiaInfo.m_cType = UIA_TextControlTypeId;
            wrl::ComPtr<IUIAutomationTextRange> spUIAutomationTextRange;
            wrl::ComPtr<IUIAutomationTextPattern> spTextPattern;
            wrl::ComPtr<IUIAutomationTextRange> spResultUIAutomationTextRange;
            AutoBSTR textToFind = L"FindThis";

            RunOnUIThread([&]()
                {
                    auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                        L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' "
                        L"            xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                        L"            xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                        L"  <TextBlock x:Name='mytb' Text='' TextDecorations='Strikethrough'/>"
                        L"</StackPanel>"));
                    textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                    VERIFY_IS_NOT_NULL(textBlock);
                    xaml_automation::AutomationProperties::SetName(textBlock, ref new Platform::String(uiaInfo.m_Name));
                    TestServices::WindowHelper->WindowContent = rootPanel;
                });

            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
                    auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                    spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
                    VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());

                    WEX::Common::Throw::IfFailed(spUIAutomationElement->GetCurrentPatternAs(UIA_TextPatternId, __uuidof(IUIAutomationTextPattern), &spTextPattern),
                        L"TextIntegrationTests::FindTextInTextRange: Failed in retreiving Text Pattern.");
                    WEX::Common::Throw::IfNull(spTextPattern.Get(),
                        L"TextIntegrationTests::FindTextInTextRange: This TextBlock doesn't support Text Pattern which is required.");

                    VERIFY_SUCCEEDED(spTextPattern->get_DocumentRange(&spUIAutomationTextRange));
                    VERIFY_IS_NOT_NULL(spUIAutomationTextRange.Get());
                    VERIFY_ARE_EQUAL(spUIAutomationTextRange->FindText(textToFind, FALSE, TRUE, &spResultUIAutomationTextRange), E_NOT_SUPPORTED);
                });
        }

        void TextBlockTests::UIATextChangedEvent()
        {
            TestCleanupWrapper cleanup;
            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            RichTextBlock^ richTextBlock = nullptr;
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"mytb";
            uiaInfo.m_AutomationID = L"mytb";
            uiaInfo.m_cType = UIA_TextControlTypeId;

            Automation::AutomationClient::UIAElementInfo uiaInfo2;
            uiaInfo2.m_Name = L"myrtb";
            uiaInfo2.m_AutomationID = L"myrtb";
            uiaInfo2.m_cType = UIA_TextControlTypeId;
            auto spEvent = std::make_shared<Event>();
            wrl::ComPtr<AutomationClient::AutomationEventHandler> spTextPatternTextChangedHandler;

            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock x:Name='mytb' Text='' FontSize='15'/>"
                    L"  <RichTextBlock x:Name='myrtb' FontSize='15'/>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                VERIFY_IS_NOT_NULL(textBlock);
                richTextBlock = safe_cast<RichTextBlock^>(rootPanel->FindName(L"myrtb"));
                VERIFY_IS_NOT_NULL(richTextBlock);

                xaml_automation::AutomationProperties::SetName(textBlock, ref new Platform::String(uiaInfo.m_Name));
                xaml_automation::AutomationProperties::SetName(richTextBlock, ref new Platform::String(uiaInfo2.m_Name));

                TestServices::WindowHelper->WindowContent = rootPanel;
            });

            // Test TextBlock
            TestServices::WindowHelper->WaitForIdle();
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);
                spTextPatternTextChangedHandler.Attach(new AutomationClient::AutomationEventHandler(spAutomationClientManager, spEvent, TreeScope_Subtree, UIA_Text_TextChangedEventId));
                spTextPatternTextChangedHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                textBlock->Text = "Hello"; // change text
            });

            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, spEvent->TimesFired()); // Fired only once.
            spEvent->Reset();

            RunOnUIThread([&]()
            {
                textBlock->Text = "Hello Again"; // change text again
            });

            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, spEvent->TimesFired()); // Fired only once.
            spEvent->Reset();

            // Insert a Run into the Inlines collection.
            Run^ run = nullptr;
            RunOnUIThread([&]()
            {
                run = ref new Run();
                run->Text = "Some text in run";
                textBlock->Inlines->InsertAt(0,run);
            });

            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, spEvent->TimesFired()); // Fired only once.
            spEvent->Reset();

            RunOnUIThread([&]()
            {
                run->Text = "Some other text in run"; // change text in the run.
            });

            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(1, spEvent->TimesFired()); // Fired only once.
            spEvent->Reset();

            // Test RichTextBlock
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spTextPatternTextChangedHandler->RemoveEventHandler();
                auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo2);
                spTextPatternTextChangedHandler.Attach(new AutomationClient::AutomationEventHandler(spAutomationClientManager, spEvent, TreeScope_Subtree, UIA_Text_TextChangedEventId));
                spTextPatternTextChangedHandler->AttachEventHandler();
            });

            RunOnUIThread([&]()
            {
                 Paragraph^ p = ref new Paragraph();
                 richTextBlock->Blocks->Append(p); // Paragraph added to the Blocks, fire once.
                 Run^ run = ref new Run();
                 run->Text = "Some text in run";
                 p->Inlines->InsertAt(0,run); // Inlines collection created in Paragraph, fire once; Run added to Inlines collection, fire once.
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(3, spEvent->TimesFired()); // Fired 3 times, total.
            spEvent->Reset();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                spTextPatternTextChangedHandler->RemoveEventHandler();
            });

            TestServices::WindowHelper->WaitForIdle();
        }

        //------------------------------------------------------------------------
        // Test case: test the DebugSetting IsTextPerformanceVisualizationEnabled
        //------------------------------------------------------------------------
        void TextBlockTests::IsTextPerformanceVisualizationEnabled()
        {
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = nullptr;
                Application::Current->DebugSettings->IsTextPerformanceVisualizationEnabled = true;
            });
            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "SimpleTextBlock.xaml"));
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;
            });

            TestServices::WindowHelper->WaitForIdle();
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "1");

            RunOnUIThread([&]()
            {
                Application::Current->DebugSettings->IsTextPerformanceVisualizationEnabled = false;
            });

            TestServices::WindowHelper->WaitForIdle();
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "2");
        }

        void TextBlockTests::SelectionChangedEvent()
        {
            TestCleanupWrapper cleanup;

            TextBlock^ textBlock = nullptr;

            auto textBlockSelectionChangedEvent = std::make_shared<Event>();
            auto textSelectionChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBlock, SelectionChanged);

            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "TextBlockEventTests.xaml"));
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"textBlock"));
                VERIFY_IS_NOT_NULL(textBlock);

                TestServices::WindowHelper->WindowContent = root;

                textSelectionChangedRegistration.Attach(
                    textBlock,
                    ref new xaml::RoutedEventHandler(
                    [textBlockSelectionChangedEvent](Platform::Object^, xaml::IRoutedEventArgs^)
                {
                    textBlockSelectionChangedEvent->Set();
                }));
            });
            TestServices::WindowHelper->WaitForIdle();

            // Select some text by click and dragging
            TestServices::InputHelper->DragToCenter(textBlock, -100 /*relX*/, 0 /*relY*/, 0.5 /*velocityFactor*/);

            // Verify some text was selected
            textBlockSelectionChangedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
            VERIFY_IS_TRUE(textBlockSelectionChangedEvent->HasFired());

            RunOnUIThread([&]()
            {
                // take richTextBlock of the tree
                UINT index;
                root->Children->IndexOf(textBlock, &index);
                root->Children->RemoveAt(index);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                root->Children->Append(textBlock);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                textBlock->SelectAll();
            });
            // Verify some text was selected
            textBlockSelectionChangedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
            VERIFY_IS_TRUE(textBlockSelectionChangedEvent->HasFired());
        }

        void TextBlockTests::SelectionTextUpdate()
        {
            TestCleanupWrapper cleanup;

            TextBlock^ textBlock = nullptr;
            Platform::String ^strToChange = "Simple Text";

            auto textBlockGotFocusEvent = std::make_shared<Event>();
            auto textBlockLeftGotFocusRegistration = CreateSafeEventRegistration(xaml_controls::TextBlock, GotFocus);

            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "TextBlockEventTests.xaml"));
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"textBlock"));
                VERIFY_IS_NOT_NULL(textBlock);

                TestServices::WindowHelper->WindowContent = root;

                textBlockLeftGotFocusRegistration.Attach(
                    textBlock,
                    ref new xaml::RoutedEventHandler(
                        [textBlockGotFocusEvent](Platform::Object^, xaml::IRoutedEventArgs^)
                {
                    textBlockGotFocusEvent->Set();
                }));
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                textBlock->Focus(FocusState::Pointer);
            });

            textBlockGotFocusEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                textBlock->Text = strToChange;
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(textBlock->Text == strToChange);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::DisableTextSelection()
        {
            TestCleanupWrapper cleanup;

            TextBlock^ textBlock = nullptr;
            Platform::String ^strToChange = "Simple Text";

            auto textBlockGotFocusEvent = std::make_shared<Event>();
            auto textBlockLeftGotFocusRegistration = CreateSafeEventRegistration(xaml_controls::TextBlock, GotFocus);
            auto textBlockSelectionChangedEvent = std::make_shared<Event>();
            auto textSelectionChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBlock, SelectionChanged);

            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "TextBlockEventTests.xaml"));
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"textBlock"));
                VERIFY_IS_NOT_NULL(textBlock);

                TestServices::WindowHelper->WindowContent = root;

                textBlockLeftGotFocusRegistration.Attach(
                    textBlock,
                    ref new xaml::RoutedEventHandler(
                        [textBlockGotFocusEvent](Platform::Object^, xaml::IRoutedEventArgs^)
                {
                    textBlockGotFocusEvent->Set();
                }));

                textSelectionChangedRegistration.Attach(
                    textBlock,
                    ref new xaml::RoutedEventHandler(
                        [textBlockSelectionChangedEvent](Platform::Object^, xaml::IRoutedEventArgs^)
                {
                    textBlockSelectionChangedEvent->Set();
                }));

            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->Tap(textBlock);

            textBlockGotFocusEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            textBlockSelectionChangedEvent->Reset();
            RunOnUIThread([&]()
            {
                textBlock->IsTextSelectionEnabled = false;
                textBlock->SelectAll();
            });

            TestServices::WindowHelper->WaitForIdle();

            // Verify no text was selected
            textBlockSelectionChangedEvent->WaitForNoThrow(std::chrono::milliseconds(200));
            VERIFY_IS_TRUE(!textBlockSelectionChangedEvent->HasFired());
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]() // enable test selection
            {
                textBlock->IsTextSelectionEnabled = true;
                textBlock->SelectAll();
            });

            TestServices::WindowHelper->WaitForIdle();

            // Verify text is selected
            textBlockSelectionChangedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            textBlockSelectionChangedEvent->Reset();
            RunOnUIThread([&]() // disable selection again, this time without grippers active
            {
                textBlock->IsTextSelectionEnabled = false;
                textBlock->SelectAll();
            });

            TestServices::WindowHelper->WaitForIdle();

            // Verify no text was selected
            textBlockSelectionChangedEvent->WaitForNoThrow(std::chrono::milliseconds(200));
            VERIFY_IS_TRUE(!textBlockSelectionChangedEvent->HasFired());
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::TextUpdatesWithFocus()
        {
            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 500));

            TextBlock^ textBlock = nullptr;

            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <TextBlock x:Name='mytb' Text='Test Text' IsTextSelectionEnabled='True'/>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                VERIFY_IS_NOT_NULL(textBlock);
                TestServices::WindowHelper->WindowContent = rootPanel;
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Setting focus to text block and selecting text");
            RunOnUIThread([&]()
            {
                TextPointer^ start = textBlock->ContentStart;
                TextPointer^ end = textBlock->ContentEnd;
                textBlock->Focus(FocusState::Pointer);
                textBlock->Select(start, end);
            });
            TestServices::WindowHelper->WaitForIdle();

            // Change the text formatting to get a new arrange
            LOG_OUTPUT(L"Changing Character Spacing to 2");
            RunOnUIThread([&]()
            {
                textBlock->CharacterSpacing = 2;
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"FormatChange");

            // First addition of text will verify that we render correctly if the selection changes
            // since adding text will collapse the selection to the start.
            LOG_OUTPUT(L"Changing text to: Test Text 2");
            RunOnUIThread([&]()
            {
                textBlock->Text = L"Test Text 2";
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"SelectionChange");

            // Second addition will verify that we render correctly if the selection doesn't change
            // since it will still be collapsed at the start from the previous add.
            LOG_OUTPUT(L"Changing text to: Test Text 3");
            RunOnUIThread([&]()
            {
                textBlock->Text = L"Test Text 3";
            });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"NoSelectionChange");
        }

        void TextBlockTests::UpdateFontScale()
        {
            DCompValidationHelper(L"TextBlockWithPopup.xaml", 1.0f, MockDComp::SurfaceComparison::NoComparison, 3.5f);
        }

        void TextBlockTests::LineHeightScaleWithFontScale()
        {
            DCompValidationHelper(L"TextBlockLineScale.xaml", 1.0f, MockDComp::SurfaceComparison::NoComparison, 3.5f);
        }

        void TextBlockTests::MixedFontFamily()
        {
            DCompValidationHelper(L"MixedFontFamily.xaml", 1.0f, MockDComp::SurfaceComparison::NoComparison);
        }

        void TextBlockTests::Typography()
        {
            DCompValidationHelper(L"TextBlockTypography.xaml", 1.0f, MockDComp::SurfaceComparison::NoComparison);
        }

        void TextBlockTests::TextBlockSelectionWUCFull()
        {
            TextBlockSelection(DCompRendering::WUCCompleteSynchronousCompTree);
        }

        void TextBlockTests::TextBlockSelection(DCompRendering dcompRendering)
        {
            TextBlock^ textBlock = nullptr;
            TextPointer^ selectionStartPointer = nullptr;
            TextPointer^ selectionEndPointer = nullptr;
            Platform::String ^selectedText = "abc";

            WUCRenderingScopeGuard guard(dcompRendering, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "TextBlockSelectionTests.xaml"));

            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;
            });

            // Scenario 1: Tap a deafult Textblock and select a word.
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"tb1"));
                VERIFY_IS_NOT_NULL(textBlock);
            });

            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->Tap(textBlock);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(textBlock->SelectedText->Equals(selectedText));
            });

            // Scenario 2: Tap a BitmapCache Textblock and select a word.
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"tb2"));
                VERIFY_IS_NOT_NULL(textBlock);
                textBlock->Focus(FocusState::Pointer);
            });

            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->Tap(textBlock);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(textBlock->SelectedText->Equals(selectedText));
            });

            // Scenario 3: Tap a RTL TextBlock and select a word.
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"tb3"));
                VERIFY_IS_NOT_NULL(textBlock);
                textBlock->Focus(FocusState::Pointer);
            });

            TestServices::WindowHelper->WaitForIdle();
            TestServices::InputHelper->Tap(textBlock);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(textBlock->SelectedText->Equals(selectedText));
            });

            // Scenario 4: Select all text in an Arabic TextBlock.
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"tb4"));
                VERIFY_IS_NOT_NULL(textBlock);
                textBlock->Focus(FocusState::Pointer);
                textBlock->SelectAll();
            });

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                selectedText = L"\u0634\u0644\u0624\u064a\u062b\u0628\u0644\u062a\u0647\u062a\u0646\u0645\u0629\u0649";
                VERIFY_IS_TRUE(textBlock->SelectedText->Equals(selectedText));
            });

            // Scenario 5: Drag select a RTL TextBlock with Bidi content.
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"tb5"));
                VERIFY_IS_NOT_NULL(textBlock);
                textBlock->Focus(FocusState::Pointer);
            });

            // Select some text by click and dragging
            TestServices::InputHelper->DragFromCenter(textBlock, 100 /*relX*/, 0 /*relY*/, 0.5 /*velocityFactor*/);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
             {
                 selectedText = L"\u0634\u0644\u0624\u064a\u062b";
                 VERIFY_IS_TRUE(textBlock->SelectedText->Equals(selectedText));
             });

            // Scenario 6: Use TextPointer to select a TextBlock that contains clusters.
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"tb6"));
                VERIFY_IS_NOT_NULL(textBlock);
                textBlock->Focus(FocusState::Pointer);
                selectionStartPointer = textBlock->ContentStart;
                selectionEndPointer = textBlock->ContentStart;
                selectionEndPointer = selectionEndPointer->GetPositionAtOffset(2,LogicalDirection::Forward);
                VERIFY_IS_NOT_NULL(selectionEndPointer, L"TextPointer should be able to move forward without problem");
                textBlock->Select(selectionStartPointer, selectionEndPointer); // Select the first cluster.
            });
            TestServices::WindowHelper->WaitForIdle();
            // Verify the correct cluster is selected.
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "cluster");
            TestServices::WindowHelper->WaitForIdle();

            // Scenario 7: Select all text in a multi-line wrapping TextBlock.
            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(L"tb7"));
                VERIFY_IS_NOT_NULL(textBlock);
                textBlock->Focus(FocusState::Pointer);
                textBlock->SelectAll();
            });
            TestServices::WindowHelper->WaitForIdle();
            // Verify the selection rendering is correct.
            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "wrap");
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::HyperlinkSelection()
        {
            TestCleanupWrapper cleanup;
            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' Margin='0,25,0,0' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock IsTextSelectionEnabled='True' x:Name='mytb'><Hyperlink>This is a Hyperlink</Hyperlink></TextBlock>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"mytb"));
                VERIFY_IS_NOT_NULL(textBlock);
                TestServices::WindowHelper->WindowContent = rootPanel;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                textBlock->Focus(FocusState::Pointer);
            });

            TestServices::WindowHelper->WaitForIdle();

            // Select some text by click and dragging
            TestServices::InputHelper->DragFromCenter(textBlock, 100 /*relX*/, 0 /*relY*/, 0.5 /*velocityFactor*/);

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
             {
                 Platform::String ^selectedText = "Hyperlink";
                 VERIFY_IS_TRUE(textBlock->SelectedText->Equals(selectedText));
             });
        }

        void TextBlockTests::ImageFontsWUCFull()
        {
            // Emoji / color-font glyphs rasterize a hair differently between OS builds (no JPEG here),
            // so allow the small per-channel tolerance.
            ImageCompareToleranceGuard tolerance(RENDER_COMPARE_TOLERANCE_SMALL);
            DCompValidationHelper(L"ImageFonts.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly, 1.0f, DCompRendering::WUCCompleteSynchronousCompTree);
        }

        void TextBlockTests::TilingWUCFull()
        {
            DCompValidationHelper(L"TextBlockTiling.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly, 1.0f, DCompRendering::WUCCompleteSynchronousCompTree);
        }

        void TextBlockTests::BatchingWUCFull()
        {
            DCompValidationHelper(L"TextBlockBatching.xaml", 1.0f, MockDComp::SurfaceComparison::ReferencedOnly, 1.0f, DCompRendering::WUCCompleteSynchronousCompTree);
        }

        //------------------------------------------------------------------------
        // Test case: test invalid WSS settings.
        //------------------------------------------------------------------------
        void TextBlockTests::InvalidWSS()
        {
            TestCleanupWrapper cleanup;

            Platform::String ^textString = "Hello";
            Grid^ rootGrid = nullptr;
            TextBlock^ tb = nullptr;

            RunOnUIThread([&]()
            {
                rootGrid = ref new Grid;
                TestServices::WindowHelper->WindowContent = rootGrid;
            });
            TestServices::WindowHelper->WaitForIdle();

            // All TextBlocks rendered should be in green color, that means they are using DWriteTextLayout for measure/arrange.
            RuntimeEnabledFeatureOverride featureDrawDWriteTextLayoutInGreen(RuntimeFeatureBehavior::RuntimeEnabledFeature::DrawDWriteTextLayoutInGreen, true);

            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(800, 600));

            RunOnUIThread([&]()
            {
                StackPanel^ stackPanel = ref new StackPanel();
                tb = ref new TextBlock();
                tb->Text = textString;
                tb->FontStretch = static_cast<::Windows::UI::Text::FontStretch>(10);
                ::Windows::UI::Text::FontWeight weight;
                weight.Weight = 2000;
                tb->FontWeight = weight;
                tb->FontStyle = static_cast<::Windows::UI::Text::FontStyle>(3);
                stackPanel->Children->Append(tb);
                rootGrid->Children->Append(stackPanel);
            });

            // App should not crash.
            TestServices::WindowHelper->WaitForIdle();
        }

        //------------------------------------------------------------------------
        // Test case: verify that multi-line Text takes its reading direction and
        // DetectFromContent alignment from the first line that has a letter, as
        // the same text in Runs does.
        //------------------------------------------------------------------------
        void TextBlockTests::TextReadingDirectionFromFirstLetterOnAnyLine()
        {
            TestCleanupWrapper cleanup;

            StackPanel^ rootPanel = nullptr;

            RunOnUIThread([&]()
            {
                rootPanel = safe_cast<StackPanel^>(XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' HorizontalAlignment='Left'>"
                    L"  <StackPanel.Resources>"
                    L"    <Style TargetType='TextBlock'>"
                    L"      <Setter Property='FontFamily' Value='Segoe UI'/>"
                    L"      <Setter Property='FontSize' Value='32'/>"
                    L"      <Setter Property='Width' Value='300'/>"
                    L"      <Setter Property='TextAlignment' Value='DetectFromContent'/>"
                    L"    </Style>"
                    L"  </StackPanel.Resources>"
                    L"  <TextBlock x:Name='hebrewText'/>"
                    L"  <TextBlock x:Name='hebrewCrLfText'/>"
                    L"  <TextBlock x:Name='hebrewRuns'><Run Text='123'/><LineBreak/><Run x:Name='hebrewRun'/></TextBlock>"
                    L"  <TextBlock x:Name='englishText' FlowDirection='RightToLeft'/>"
                    L"  <TextBlock x:Name='englishRuns' FlowDirection='RightToLeft'><Run Text='09/12/2026'/><LineBreak/><Run Text='Meeting moved.'/></TextBlock>"
                    L"</StackPanel>"));

                Platform::String^ hebrew = L"שלום עולם.";
                safe_cast<TextBlock^>(rootPanel->FindName(L"hebrewText"))->Text = ref new Platform::String(L"123\r") + hebrew;
                safe_cast<TextBlock^>(rootPanel->FindName(L"hebrewCrLfText"))->Text = ref new Platform::String(L"123\r\n") + hebrew;
                safe_cast<Run^>(rootPanel->FindName(L"hebrewRun"))->Text = hebrew;
                safe_cast<TextBlock^>(rootPanel->FindName(L"englishText"))->Text = L"09/12/2026\rMeeting moved.";
                TestServices::WindowHelper->WindowContent = rootPanel;
            });
            TestServices::WindowHelper->WaitForIdle();

            // The ink of the first line, as a fraction of the width: the columns with ink in the top quarter.
            auto firstLineInk = [&](Platform::String^ name)
            {
                UIElement^ element = nullptr;
                RunOnUIThread([&]()
                {
                    element = safe_cast<UIElement^>(rootPanel->FindName(name));
                });
                const CapturedPixels captured = CaptureElement(element);
                VERIFY_IS_GREATER_THAN(captured.width, 0);
                int left = captured.width;
                int right = -1;
                for (int y = 0; y < captured.height / 4; y++)
                {
                    for (int x = 0; x < captured.width; x++)
                    {
                        if ((captured.At(x, y) >> 24) > 64)
                        {
                            left = (std::min)(left, x);
                            right = (std::max)(right, x);
                        }
                    }
                }
                VERIFY_IS_GREATER_THAN_OR_EQUAL(right, left, L"The first line has ink");
                const float leftFraction = static_cast<float>(left) / captured.width;
                const float rightFraction = static_cast<float>(right + 1) / captured.width;
                LOG_OUTPUT(L"%s: %dx%d pixels, first line ink %d..%d (%f..%f of the width)",
                    name->Data(), captured.width, captured.height, left, right, leftFraction, rightFraction);
                return std::make_pair(leftFraction, rightFraction);
            };

            // A left-to-right TextBlock whose first letter is Hebrew: both lines at the right edge.
            for (const wchar_t* nameText : { L"hebrewRuns", L"hebrewText", L"hebrewCrLfText" })
            {
                Platform::String^ name = ref new Platform::String(nameText);
                VERIFY_IS_GREATER_THAN(firstLineInk(name).first, 0.5f, L"The first line is at the right edge");
            }

            // A right-to-left TextBlock whose first letter is Latin: both lines start at the left edge (a right-aligned
            // date would start near the middle).
            for (const wchar_t* nameText : { L"englishRuns", L"englishText" })
            {
                Platform::String^ name = ref new Platform::String(nameText);
                VERIFY_IS_LESS_THAN(firstLineInk(name).first, 0.1f, L"The first line starts at the left edge");
            }
        }

        void TextBlockTests::TextReadingDirectionFromAnyLineOrdersFirstLine()
        {
            TestCleanupWrapper cleanup;

            StackPanel^ rootPanel = nullptr;
            Platform::String^ hebrew = L"שלום עולם.";

            // Name, text (or nullptr for Runs: first line, LineBreak, hebrew), first line for Runs.
            struct Block
            {
                const wchar_t* name;
                Platform::String^ text;
                Platform::String^ runFirstLine;
            };

            std::vector<Block> blocks;
            blocks.push_back({ L"timeText", ref new Platform::String(L"10:00 - 11:00\r") + hebrew, nullptr });
            blocks.push_back({ L"timeRuns", nullptr, L"10:00 - 11:00" });
            blocks.push_back({ L"timeAsWritten", L"10:00 - 11:00", nullptr });
            blocks.push_back({ L"timeSwapped", L"11:00 - 10:00", nullptr });
            blocks.push_back({ L"phoneText", ref new Platform::String(L"555 1234\r") + hebrew, nullptr });
            blocks.push_back({ L"phoneRuns", nullptr, L"555 1234" });
            blocks.push_back({ L"phoneAsWritten", L"555 1234", nullptr });
            blocks.push_back({ L"phoneSwapped", L"1234 555", nullptr });
            blocks.push_back({ L"dotsText", ref new Platform::String(L"123\r") + hebrew + ref new Platform::String(L"............"), nullptr });
            blocks.push_back({ L"dotsRuns", nullptr, L"123" });

            std::vector<TextBlock^> elements; // in the order of blocks
            RunOnUIThread([&]()
            {
                rootPanel = ref new StackPanel();
                rootPanel->HorizontalAlignment = Microsoft::UI::Xaml::HorizontalAlignment::Left;
                for (const Block& block : blocks)
                {
                    // TextAlignment Left keeps every line at the left edge whatever the reading direction, so only the
                    // order within the lines shows the direction.
                    auto textBlock = ref new TextBlock();
                    textBlock->FontFamily = ref new FontFamily(L"Segoe UI");
                    textBlock->FontSize = 32;
                    textBlock->Width = 300;
                    textBlock->TextAlignment = TextAlignment::Left;
                    if (block.text != nullptr)
                    {
                        textBlock->Text = block.text;
                    }
                    else
                    {
                        auto first = ref new Run();
                        first->Text = block.runFirstLine;
                        auto second = ref new Run();
                        second->Text = std::wstring(block.name) == L"dotsRuns" ? hebrew + ref new Platform::String(L"............") : hebrew;
                        textBlock->Inlines->Append(first);
                        textBlock->Inlines->Append(ref new LineBreak());
                        textBlock->Inlines->Append(second);
                    }
                    elements.push_back(textBlock);
                    rootPanel->Children->Append(textBlock);
                }
                TestServices::WindowHelper->WindowContent = rootPanel;
            });
            TestServices::WindowHelper->WaitForIdle();

            // The columns with ink in rows [top, bottom), from the first inked column on.
            auto inkColumns = [&](const wchar_t* name, int top, int bottom, int* firstColumn)
            {
                TextBlock^ element = nullptr;
                for (size_t i = 0; i < blocks.size(); i++)
                {
                    if (std::wstring(blocks[i].name) == name)
                    {
                        element = elements[i];
                    }
                }
                VERIFY_IS_NOT_NULL(element);
                const CapturedPixels captured = CaptureElement(element);
                VERIFY_IS_GREATER_THAN(captured.width, 0);
                std::vector<bool> columns(captured.width, false);
                for (int y = top; y < (std::min)(bottom, captured.height); y++)
                {
                    for (int x = 0; x < captured.width; x++)
                    {
                        if ((captured.At(x, y) >> 24) > 64)
                        {
                            columns[x] = true;
                        }
                    }
                }
                int first = 0;
                while (first < captured.width && !columns[first])
                {
                    first++;
                }
                VERIFY_IS_LESS_THAN(first, captured.width, L"The rows have ink");
                *firstColumn = first;
                return std::make_pair(std::vector<bool>(columns.begin() + first, columns.end()), captured.width);
            };

            // The first line (the top 21 rows) compared with the same line as written and with its two numbers swapped,
            // both laid out left to right: the number of ink columns that differ from each.
            auto firstLineOrder = [&](const wchar_t* name, const wchar_t* asWritten, const wchar_t* swapped)
            {
                int unused = 0;
                const auto line = inkColumns(name, 0, 21, &unused).first;
                auto distance = [&](const wchar_t* reference)
                {
                    const auto other = inkColumns(reference, 0, 21, &unused).first;
                    int count = 0;
                    for (size_t x = 0; x < (std::max)(line.size(), other.size()); x++)
                    {
                        const bool a = x < line.size() && line[x];
                        const bool b = x < other.size() && other[x];
                        count += (a != b) ? 1 : 0;
                    }
                    return count;
                };
                const int toWritten = distance(asWritten);
                const int toSwapped = distance(swapped);
                LOG_OUTPUT(L"%s: first line differs from '%s' in %d columns, from '%s' in %d columns",
                    name, asWritten, toWritten, swapped, toSwapped);
                return std::make_pair(toWritten, toSwapped);
            };

            // A left-to-right TextBlock whose first letter is Hebrew reads right to left, so the numbers of its first line
            // are laid out right to left: "10:00 - 11:00" shows as "11:00 - 10:00", for Text as for Runs.
            // Left aligned, a right-to-left second line puts its trailing periods first, so the Hebrew starts away from the
            // left edge. The rows are the upper half of the second line, where the periods have no ink.
            auto secondLineStart = [&](const wchar_t* name)
            {
                int firstColumn = 0;
                const auto columns = inkColumns(name, 43, 64, &firstColumn);
                const float start = static_cast<float>(firstColumn) / columns.second;
                LOG_OUTPUT(L"%s: second line's Hebrew starts at %f of the width", name, start);
                return start;
            };

            // Every block is measured before the checks, so each value is logged.
            const auto timeRuns = firstLineOrder(L"timeRuns", L"timeAsWritten", L"timeSwapped");
            const auto timeText = firstLineOrder(L"timeText", L"timeAsWritten", L"timeSwapped");
            const auto phoneRuns = firstLineOrder(L"phoneRuns", L"phoneAsWritten", L"phoneSwapped");
            const auto phoneText = firstLineOrder(L"phoneText", L"phoneAsWritten", L"phoneSwapped");
            const float dotsRuns = secondLineStart(L"dotsRuns");
            const float dotsText = secondLineStart(L"dotsText");

            VERIFY_IS_LESS_THAN(timeRuns.second * 2, timeRuns.first, L"Runs: the first line's numbers are laid out right to left");
            VERIFY_IS_LESS_THAN(timeText.second * 2, timeText.first, L"Text: the first line's numbers are laid out right to left");
            VERIFY_IS_LESS_THAN(phoneRuns.second * 2, phoneRuns.first, L"Runs: the first line's numbers are laid out right to left");
            VERIFY_IS_LESS_THAN(phoneText.second * 2, phoneText.first, L"Text: the first line's numbers are laid out right to left");
            VERIFY_IS_GREATER_THAN(dotsRuns, 0.2f, L"Runs: the second line reads right to left");
            VERIFY_IS_GREATER_THAN(dotsText, 0.2f, L"Text: the second line reads right to left");
        }

        void TextBlockTests::StartEndHorizontalTextAlignment()
        {
            TestCleanupWrapper cleanup;

            TextBlock^ textBlock = nullptr;
            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "TextBlockEventTests.xaml"));

            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;

                textBlock = safe_cast<TextBlock^>(root->FindName(L"textBlock"));
                VERIFY_IS_NOT_NULL(textBlock);

                // HorizontalTextAlignment::Start should be the same as TextAlignment::Left
                textBlock->HorizontalTextAlignment = TextAlignment::Start;
                VERIFY_IS_TRUE(textBlock->TextAlignment == TextAlignment::Left);

                // HorizontalTextAlignment::End should be the same as TextAlignment::Right
                textBlock->HorizontalTextAlignment = TextAlignment::End;
                VERIFY_IS_TRUE(textBlock->TextAlignment == TextAlignment::Right);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::NoContextFlyoutWhenSelectionIsDisabled()
        {
            TestCleanupWrapper cleanup;

            ::Windows::Foundation::Size size(400, 400);
            TestServices::WindowHelper->SetWindowSizeOverride(size);
            TextBlock^ textBlock = nullptr;
            xaml_primitives::FlyoutBase^ flyoutBase = nullptr;
            auto contextFlyoutOpenedEvent = std::make_shared<Event>();
            auto contextFlyoutOpenedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);

            RunOnUIThread([&]()
            {
                auto rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' > "
                    L"  <TextBlock x:Name='textBlock' FontSize='32' IsTextSelectionEnabled='False'><Hyperlink FontSize='15'>This is a hyperlink</Hyperlink></TextBlock>"
                    L"</StackPanel>"));
                textBlock = safe_cast<TextBlock^>(rootPanel->FindName(L"textBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
                flyoutBase = textBlock->ContextFlyout;
                VERIFY_IS_NOT_NULL(flyoutBase);

                contextFlyoutOpenedRegistration.Attach(
                    flyoutBase,
                    ref new wf::EventHandler<Platform::Object^>(
                        [&](Platform::Object^, Platform::Object^)
                {
                    LOG_OUTPUT(L"ContextFlyout opened...");
                    contextFlyoutOpenedEvent->Set();
                }));

                TestServices::WindowHelper->WindowContent = rootPanel;
            });

            TestServices::WindowHelper->WaitForIdle();
            LOG_OUTPUT(L"Make sure TextBlock has the focus...");
            RunOnUIThread([&]()
            {
                textBlock->Focus(FocusState::Pointer);
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"Press menu key and check if ContextFlyout can be opened...");
            TestServices::KeyboardHelper->PressKeySequence("$d$_apps#$u$_apps");
            contextFlyoutOpenedEvent->WaitForNoThrow(std::chrono::milliseconds(100));
            VERIFY_IS_FALSE(contextFlyoutOpenedEvent->HasFired());

            LOG_OUTPUT(L"Hold and check if ContextFlyout can be opened...");
            TestServices::InputHelper->Hold(textBlock);
            contextFlyoutOpenedEvent->WaitForNoThrow(std::chrono::milliseconds(100));
            VERIFY_IS_FALSE(contextFlyoutOpenedEvent->HasFired());

            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::WordBreakerSelection()
        {
            TestCleanupWrapper cleanup;
            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);

            TextBlock^ textBlock = nullptr;

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "WordBreakerTests.xaml"));

            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;
                textBlock = safe_cast<TextBlock^>(root->FindName("textBlock"));
                VERIFY_IS_NOT_NULL(textBlock);
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::InputHelper->Tap(textBlock, 0.3f, 0.5f);
            TestServices::InputHelper->Tap(textBlock, 0.3f, 0.5f);
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(textBlock->SelectedText->Equals("!!!"));
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::InputHelper->Tap(textBlock, 0.25f, 0.5f);
            TestServices::InputHelper->Tap(textBlock, 0.25f, 0.5f);
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(textBlock->SelectedText->Equals("text"));
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::TextBlockWordBreakerNavigation()
        {
            TestCleanupWrapper cleanup;

            TextBlock^ textBlock = nullptr;
            Automation::AutomationClient::UIAElementInfo uiaInfo;
            uiaInfo.m_Name = L"TextBlock";

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "WordBreakerTests.xaml"));

            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;
                textBlock = safe_cast<TextBlock^>(root->FindName("textBlock"));
                VERIFY_IS_NOT_NULL(textBlock);

                xaml_automation::AutomationProperties::SetName(textBlock, ref new Platform::String(uiaInfo.m_Name));
            });
            TestServices::WindowHelper->WaitForIdle();

            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                wrl::ComPtr<IUIAutomationElement> spUIAutomationElement;
                wrl::ComPtr<IUIAutomationTextPattern> spTextPattern;
                wrl::ComPtr<IUIAutomationTextRange> spUIAutomationTextRange;
                AutoBSTR textFromTextRange;

                auto spAutomationClientManager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfo(uiaInfo);

                // Get TextPattern
                spAutomationClientManager->GetCurrentUIAutomationElement(&spUIAutomationElement);
                VERIFY_IS_NOT_NULL(spUIAutomationElement.Get());
                VERIFY_SUCCEEDED(spUIAutomationElement->GetCurrentPatternAs(UIA_TextPatternId, __uuidof(IUIAutomationTextPattern), &spTextPattern));
                VERIFY_IS_NOT_NULL(spTextPattern.Get());

                // Get DocumentRange
                VERIFY_SUCCEEDED(spTextPattern->get_DocumentRange(spUIAutomationTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_NOT_NULL(spUIAutomationTextRange.Get());
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"This is some text. !!! In a text block?\r\nMr. Smith-Jones uses a lot of punctuation -- in his to-do lists.", textFromTextRange));

                // Move the end point to match the start
                VERIFY_SUCCEEDED(spUIAutomationTextRange->MoveEndpointByRange(TextPatternRangeEndpoint_End, spUIAutomationTextRange.Get(), TextPatternRangeEndpoint_Start));
                // Move the end point to the end of the word
                BOOL moved = FALSE;
                VERIFY_SUCCEEDED(spUIAutomationTextRange->MoveEndpointByUnit(TextPatternRangeEndpoint_End, TextUnit_Word, 1, &moved));
                VERIFY_IS_TRUE(!!moved);
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"This ", textFromTextRange));

                // Move both
                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Word, 5, &moved));
                VERIFY_IS_TRUE(!!moved);
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"In ", textFromTextRange));

                // Keep moving around, making sure we are where we expect
                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Word, 4, &moved));
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"\r\n", textFromTextRange));

                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Word, 2, &moved));
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"Smith-Jones ", textFromTextRange));

                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Word, 9, &moved));
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"to-do ", textFromTextRange));

                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Word, 1, &moved));
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"lists.", textFromTextRange));

                // Go backwards almost all the way
                VERIFY_SUCCEEDED(spUIAutomationTextRange->Move(TextUnit_Word, -21, &moved));
                VERIFY_SUCCEEDED(spUIAutomationTextRange->GetText(-1, textFromTextRange.ReleaseAndGetAddressOf()));
                VERIFY_IS_TRUE(!wcscmp(L"is ", textFromTextRange));
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::IsTextTrimmedFastPath()
        {
            IsTextTrimmedPropertyAndEventHelper(L"textBlock");
            IsTextTrimmedBindingHelper(L"textBlock");
        }

        void TextBlockTests::IsTextTrimmedSlowPath()
        {
            IsTextTrimmedPropertyAndEventHelper(L"textBlockSlowPath");
            IsTextTrimmedBindingHelper(L"textBlockSlowPath");
        }

        void TextBlockTests::RasterizationScale()
        {
            WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

            RunOnUIThread([&]()
            {
                TextBlock^ textBlock = ref new TextBlock();
                textBlock->FontSize = 40;
                textBlock->Text = "Hello";

                TextBlock^ complexTextBlock = ref new TextBlock();
                complexTextBlock->Text = "1234567890-1234567890-1234567890-1234567890-1234567890";
                complexTextBlock->FontSize = 30;
                complexTextBlock->Width = 200;
                complexTextBlock->TextWrapping = TextWrapping::Wrap;
                complexTextBlock->LineHeight = 10;

                StackPanel^ root = ref new StackPanel();
                root->RasterizationScale = 2;
                root->Children->Append(textBlock);
                root->Children->Append(complexTextBlock);

                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
        }

        void TextBlockTests::IsTextTrimmedPropertyAndEventHelper(Platform::String^ textBlockName)
        {
            TestCleanupWrapper cleanup;

            TextBlock^ textBlock = nullptr;
            Platform::String^ originalText = nullptr;
            Platform::String^ longerText = "This is text This is text This is text";
            double originalWidth = 0;
            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "TextBlockEventTests.xaml"));

            auto textBlockIsTextTrimmedChangedEvent = std::make_shared<Event>();
            auto textBlockIsTextTrimmedChangedRegistration = CreateSafeEventRegistration(xaml_controls::TextBlock, IsTextTrimmedChanged);

            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(textBlockName));
                VERIFY_IS_NOT_NULL(textBlock);

                // Turn on text trimming
                textBlock->TextTrimming = TextTrimming::CharacterEllipsis;
                TestServices::WindowHelper->WindowContent = root;

                textBlockIsTextTrimmedChangedRegistration.Attach(
                    textBlock,
                    ref new ::Windows::Foundation::TypedEventHandler<TextBlock^, IsTextTrimmedChangedEventArgs^>(
                        [textBlockIsTextTrimmedChangedEvent](Platform::Object^ sender, xaml_controls::IsTextTrimmedChangedEventArgs^ args)
                {
                    // Event has been triggered
                    textBlockIsTextTrimmedChangedEvent->Set();
                }));

            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Original text should not be trimmed
                VERIFY_IS_TRUE(!(textBlock->IsTextTrimmed));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Change the trimming state to true
                originalWidth = textBlock->Width;
                textBlock->Width = 100.0;
                originalText = textBlock->Text;
                if (textBlockName->Equals(L"textBlock"))
                {
                    textBlock->Text = longerText;
                }
                else
                {
                    textBlock->Inlines->Clear();
                    Run^ runText = ref new Run();
                    runText->Text = longerText;
                    textBlock->Inlines->Append(runText);
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            // Verify the event fired the first time
            textBlockIsTextTrimmedChangedEvent->WaitForDefault();
            VERIFY_IS_TRUE(textBlockIsTextTrimmedChangedEvent->HasFired());
            textBlockIsTextTrimmedChangedEvent->Reset();

            RunOnUIThread([&]()
            {
                // Text now should be trimmed
                VERIFY_IS_TRUE(textBlock->IsTextTrimmed);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Change the trimming back to false
                if (textBlockName->Equals(L"textBlock"))
                {
                    textBlock->Text = originalText;
                }
                else
                {
                    textBlock->Inlines->Clear();
                    Run^ runText = ref new Run();
                    runText->Text = originalText;
                    textBlock->Inlines->Append(runText);
                }
                textBlock->Width = originalWidth;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Text should not be trimmed again
                VERIFY_IS_TRUE(!(textBlock->IsTextTrimmed));
            });
            TestServices::WindowHelper->WaitForIdle();

            // Verify the event fired again
            textBlockIsTextTrimmedChangedEvent->WaitForDefault();
            VERIFY_IS_TRUE(textBlockIsTextTrimmedChangedEvent->HasFired());
        }

        void TextBlockTests::IsTextTrimmedBindingHelper(Platform::String^ textBlockName)
        {
            TestCleanupWrapper cleanup;

            TextBlock^ textBlock = nullptr;

            Platform::String^ originalText = nullptr;
            Platform::String^ longerText = "This is text This is text This is text";
            double originalWidth = 0;
            Microsoft::UI::Xaml::Data::Binding^ binding = nullptr;
            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + "TextBlockEventTests.xaml"));

            RunOnUIThread([&]()
            {
                textBlock = safe_cast<TextBlock^>(root->FindName(textBlockName));
                VERIFY_IS_NOT_NULL(textBlock);

                // Turn on text trimming
                textBlock->TextTrimming = TextTrimming::CharacterEllipsis;

                // Bind IsTextSelectionEnabled to IsTextTrimmed
                binding = ref new Microsoft::UI::Xaml::Data::Binding();
                binding->Path = ref new PropertyPath(L"IsTextTrimmed");
                binding->ElementName = textBlockName;
                textBlock->SetBinding(TextBlock::IsTextSelectionEnabledProperty, binding);

                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Original text should not be trimmed
                VERIFY_IS_TRUE(!(textBlock->IsTextTrimmed));
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Change the trimming state to true
                originalWidth = textBlock->Width;
                textBlock->Width = 100.0;
                originalText = textBlock->Text;
                if (textBlockName->Equals(L"textBlock"))
                {
                    textBlock->Text = longerText;
                }
                else
                {
                    textBlock->Inlines->Clear();
                    Run^ runText = ref new Run();
                    runText->Text = longerText;
                    textBlock->Inlines->Append(runText);
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Text now should be trimmed
                VERIFY_IS_TRUE(textBlock->IsTextTrimmed);
                // IsTextSelectionEnabled should have changed via binding
                VERIFY_IS_TRUE(textBlock->IsTextSelectionEnabled);
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Change the trimming back to false
                if (textBlockName->Equals(L"textBlock"))
                {
                    textBlock->Text = originalText;
                }
                else
                {
                    textBlock->Inlines->Clear();
                    Run^ runText = ref new Run();
                    runText->Text = originalText;
                    textBlock->Inlines->Append(runText);
                }
                textBlock->Width = originalWidth;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                // Text should not be trimmed again
                VERIFY_IS_TRUE(!(textBlock->IsTextTrimmed));
                // IsTextSelectionEnabled should have changed via binding
                VERIFY_IS_TRUE(!(textBlock->IsTextSelectionEnabled));
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void TextBlockTests::DCompValidationHelper(
            Platform::String^ filename,
            float scale,
            MockDComp::SurfaceComparison comparisonMode,
            float fontScale,
            DCompRendering dcompRendering)
        {
            // Clear out the current window content before injecting MockDComp, to
            // MockDComp doesn't capture an image for anything currently in the content,
            // since that will interfere with the expected surface counts.
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = nullptr;
            });

            // All TextBlocks rendered should be in green color, that means they are using DWriteTextLayout for measure/arrange.
            RuntimeEnabledFeatureOverride featureDrawDWriteTextLayoutInGreen(RuntimeFeatureBehavior::RuntimeEnabledFeature::DrawDWriteTextLayoutInGreen, true);

            WUCRenderingScopeGuard guard(dcompRendering, false /*resizeWindow*/);
            TestServices::WindowHelper->SetWindowSizeOverrideWithWindowScale(wf::Size(800, 600), scale);

            Panel^ root = safe_cast<Panel^>(LoadXamlFileOnUIThread(GetResourcesPath() + filename));
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = root;
            });

            TestServices::WindowHelper->WaitForIdle();

            FontScaleOverride fontScaleOverride(fontScale);

            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                Popup^ popup = safe_cast<Popup^>(root->FindName(L"myPopup"));
                if (popup)
                {
                    popup->IsOpen = true;
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            TestServices::Utilities->VerifyMockDCompOutput(comparisonMode);

            TestServices::WindowHelper->WaitForIdle();
        }
    } }
} } } }

