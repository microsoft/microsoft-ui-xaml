// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CustomBrushes.h"
#include "RenderTargetBitmapTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <FileLoader.h>
#include <SafeEventRegistration.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <WUCRenderingScopeGuard.h>
#include <XamlFileTestEngine.h>
#include <cmath>

using namespace ::Windows::UI;
using namespace Microsoft::UI::Composition;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Shapes;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace ::Windows::Storage::Streams;
using namespace Microsoft::UI::Xaml::Media::Animation;

using namespace test_infra;
using namespace Concurrency;
using namespace MockDComp;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

Platform::String^ RenderTargetBitmapTests::GetResourcesPath() const
{
    return GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\rendering\\";
}

bool RenderTargetBitmapTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool RenderTargetBitmapTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool RenderTargetBitmapTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

//------------------------------------------------------------------------
//
// Invokes RenderTargetBitmap.RenderAsync for a simple visual tree and
// consumes the result in an Image.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::BasicRenderTargetBitmapInternal()
{
    StackPanelTestHelper(L"RTBTests-Basic.xaml", false, false);
}

//------------------------------------------------------------------------
//
// Invokes RenderTargetBitmap.RenderAsync for a Popup child visual tree and
// consumes the result in an Image.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::PopupChildRTBInternal()
{
    StackPanelTestHelper(L"RTBTests-PopupChild.xaml", false, false);
}

//------------------------------------------------------------------------
//
// Invokes RenderTargetBitmap.RenderAsync for a Popup parent visual tree and
// consumes the result in an Image.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::PopupRTBInternal()
{
    StackPanelTestHelper(L"RTBTests-Popup.xaml", false, false);
}


//------------------------------------------------------------------------
//
// Invokes RenderTargetBitmap.RenderAsync for a ScrollViewer and consumes
// the result in an Image.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::RenderScrollViewerBitmapInternal()
{
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    auto renderedEvent = std::make_shared<Event>();
    auto getPixelsEvent = std::make_shared<Event>();
    auto viewChangedEvent = std::make_shared<Event>();
    auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);

    RenderTargetBitmap^ rtb = nullptr;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
    IBuffer^ buffer = nullptr;
    ScrollViewer^ scrollViewer = nullptr;
    StackPanel^ rootStackPanel = safe_cast<StackPanel^>(LoadXamlFileOnUIThread(GetResourcesPath() + L"RTBTests-ScrollViewer.xaml"));
    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = rootStackPanel;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        scrollViewer = safe_cast<ScrollViewer^>(rootStackPanel->FindName(L"sv"));
        VERIFY_IS_NOT_NULL(scrollViewer);

        viewChangedRegistration.Attach(
            scrollViewer,
            ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
            [viewChangedEvent, scrollViewer](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
        {
            LOG_OUTPUT(L"ViewChanged raised. View=(%.3f, %.3f, %.3f), IsIntermediate=%d.",
                scrollViewer->HorizontalOffset, scrollViewer->VerticalOffset, scrollViewer->ZoomFactor, args->IsIntermediate);
            if (args->IsIntermediate == false)
            {
                LOG_OUTPUT(L"Final ViewChanged event raised.");
                viewChangedEvent->Set();
            }
        }));

        scrollViewer->ChangeView(60.0, 60.0, 1.1f, true /*disableAnimation*/);
    });

    LOG_OUTPUT(L"Waiting for the end of view change.");
    viewChangedEvent->WaitForDefault();

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(scrollViewer->HorizontalOffset, 60.0);
        VERIFY_ARE_EQUAL(scrollViewer->VerticalOffset, 60.0);
        VERIFY_ARE_EQUAL(scrollViewer->ZoomFactor, 1.1f);

        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"img"));
        VERIFY_IS_NOT_NULL(img);

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        create_task(rtb->RenderAsync(scrollViewer)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"img"));
        VERIFY_IS_NOT_NULL(img);

        img->Source = rtb;
        img->Width = scrollViewer->ActualWidth;
        img->Height = scrollViewer->ActualHeight;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"GetPixelsAsync operation completed.");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        VERIFY_IS_NOT_NULL(getPixelsCallback);
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });

    getPixelsEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Verifying bitmap content.");
        DataReader^ dataReader = DataReader::FromBuffer(buffer);
        Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
        dataReader->ReadBytes(generatedImage);
        VERIFY_ARE_EQUAL(buffer->Length, 78400u); // 140 x 140 x 4 == 78400

        LOG_OUTPUT(L"Pixel (64,42) expected to be white = %d, %d, %d, %d", generatedImage[(42 * 140 + 64) * 4], generatedImage[(42 * 140 + 64) * 4 + 1], generatedImage[(42 * 140 + 64) * 4 + 2], generatedImage[(42 * 140 + 64) * 4 + 3]);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 64) * 4], 255);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 64) * 4 + 1], 255);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 64) * 4 + 2], 255);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 64) * 4 + 3], 255);

        LOG_OUTPUT(L"Pixel (138,42) expected to be red = %d, %d, %d, %d", generatedImage[(42 * 140 + 138) * 4], generatedImage[(42 * 140 + 138) * 4 + 1], generatedImage[(42 * 140 + 138) * 4 + 2], generatedImage[(42 * 140 + 138) * 4 + 3]);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 138) * 4], 0);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 138) * 4 + 1], 0);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 138) * 4 + 2], 255);
        VERIFY_ARE_EQUAL(generatedImage[(42 * 140 + 138) * 4 + 3], 255);

        LOG_OUTPUT(L"Pixels (62,92) expected to be blue = %d, %d, %d, %d", generatedImage[(92 * 140 + 62) * 4], generatedImage[(92 * 140 + 62) * 4 + 1], generatedImage[(92 * 140 + 62) * 4 + 2], generatedImage[(92 * 140 + 62) * 4 + 3]);
        VERIFY_ARE_EQUAL(generatedImage[(92 * 140 + 62) * 4], 255);
        VERIFY_ARE_EQUAL(generatedImage[(92 * 140 + 62) * 4 + 1], 0);
        VERIFY_ARE_EQUAL(generatedImage[(92 * 140 + 62) * 4 + 2], 0);
        VERIFY_ARE_EQUAL(generatedImage[(92 * 140 + 62) * 4 + 3], 255);

        LOG_OUTPUT(L"Pixels (114,125) expected to be dark gray = %d, %d, %d, %d", generatedImage[(125 * 140 + 114) * 4], generatedImage[(125 * 140 + 114) * 4 + 1], generatedImage[(125 * 140 + 114) * 4 + 2], generatedImage[(125 * 140 + 114) * 4 + 3]);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 114) * 4], 68);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 114) * 4 + 1], 68);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 114) * 4 + 2], 68);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 114) * 4 + 3], 255);

        LOG_OUTPUT(L"Pixels (117,125) expected to be gray = %d, %d, %d, %d", generatedImage[(125 * 140 + 117) * 4], generatedImage[(125 * 140 + 117) * 4 + 1], generatedImage[(125 * 140 + 117) * 4 + 2], generatedImage[(125 * 140 + 117) * 4 + 3]);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 117) * 4], 85);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 117) * 4 + 1], 85);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 117) * 4 + 2], 85);
        VERIFY_ARE_EQUAL(generatedImage[(125 * 140 + 117) * 4 + 3], 255);

        LOG_OUTPUT(L"Pixels (114,128) expected to be gray = %d, %d, %d, %d", generatedImage[(128 * 140 + 114) * 4], generatedImage[(128 * 140 + 114) * 4 + 1], generatedImage[(128 * 140 + 114) * 4 + 2], generatedImage[(128 * 140 + 114) * 4 + 3]);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 114) * 4], 119);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 114) * 4 + 1], 119);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 114) * 4 + 2], 119);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 114) * 4 + 3], 255);

        LOG_OUTPUT(L"Pixels (117,128) expected to be light gray = %d, %d, %d, %d", generatedImage[(128 * 140 + 117) * 4], generatedImage[(128 * 140 + 117) * 4 + 1], generatedImage[(128 * 140 + 117) * 4 + 2], generatedImage[(128 * 140 + 117) * 4 + 3]);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 117) * 4], 136);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 117) * 4 + 1], 136);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 117) * 4 + 2], 136);
        VERIFY_ARE_EQUAL(generatedImage[(128 * 140 + 117) * 4 + 3], 255);
    });
}


//------------------------------------------------------------------------
//
// Invokes RenderTargetBitmap.RenderAsync for a ScrollViewer and then pans it.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::PanAfterRenderScrollViewerBitmapInternal()
{
    // Set a consistent window size and zoom scale, so that the DComp tree is predictable.
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    auto renderedEvent = std::make_shared<Event>();
    auto viewChangedEvent = std::make_shared<Event>();
    auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);

    RenderTargetBitmap^ rtb = nullptr;
    ScrollViewer^ scrollViewer = nullptr;
    StackPanel^ rootStackPanel = safe_cast<StackPanel^>(LoadXamlFileOnUIThread(GetResourcesPath() + L"RTBTests-ScrollViewer.xaml"));
    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = rootStackPanel;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        scrollViewer = safe_cast<ScrollViewer^>(rootStackPanel->FindName(L"sv"));
        VERIFY_IS_NOT_NULL(scrollViewer);

        viewChangedRegistration.Attach(
            scrollViewer,
            ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
            [viewChangedEvent, scrollViewer](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
        {
            LOG_OUTPUT(L"ViewChanged raised. View=(%.3f, %.3f, %.3f), IsIntermediate=%d.",
                scrollViewer->HorizontalOffset, scrollViewer->VerticalOffset, scrollViewer->ZoomFactor, args->IsIntermediate);
            if (args->IsIntermediate == false)
            {
                LOG_OUTPUT(L"Final ViewChanged event raised.");
                viewChangedEvent->Set();
            }
        }));

        scrollViewer->ChangeView(60.0, 60.0, 1.1f, true /*disableAnimation*/);
    });

    LOG_OUTPUT(L"Waiting for the end of view change.");
    viewChangedEvent->WaitForDefault();
    LOG_OUTPUT(L"View change done.");

    TestServices::WindowHelper->WaitForIdle();
    viewChangedEvent->Reset();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(scrollViewer->HorizontalOffset, 60.0);
        VERIFY_ARE_EQUAL(scrollViewer->VerticalOffset, 60.0);
        VERIFY_ARE_EQUAL(scrollViewer->ZoomFactor, 1.1f);

        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"img"));
        VERIFY_IS_NOT_NULL(img);

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        create_task(rtb->RenderAsync(scrollViewer)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"img"));

        img->Source = rtb;
        img->Width = scrollViewer->ActualWidth;
        img->Height = scrollViewer->ActualHeight;
    });

    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"Launching horizontal pan operation.");
    TestServices::InputHelper->PanFromCenter(scrollViewer, 100 /*relX*/, 0 /*relY*/, 1.0 /*velocityFactor*/);

    LOG_OUTPUT(L"Waiting for the end of manipulation.");
    viewChangedEvent->WaitForDefault();

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(scrollViewer->HorizontalOffset, 0.0);
        VERIFY_ARE_EQUAL(scrollViewer->VerticalOffset, 60.0);
        VERIFY_ARE_EQUAL(scrollViewer->ZoomFactor, 1.1f);
    });

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
}

void RenderTargetBitmapTests::RenderTransformRTBInternal()
{
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));

    auto renderedEvent = std::make_shared<Event>();

    Canvas^ root = nullptr;

    RenderTargetBitmap^ rtb = nullptr;
    LOG_OUTPUT(L"Get root stack panel");
    StackPanel^ rootStackPanel = safe_cast<StackPanel^>(LoadXamlFileOnUIThread(GetResourcesPath() + L"RTBTests-RenderTransform.xaml"));
    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = rootStackPanel;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Get root canvas for: TranslateRotate");
        root = safe_cast<Canvas^>(rootStackPanel->FindName(L"RootTranslateRotate"));
        VERIFY_IS_NOT_NULL(root);

        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"imgTranslateRotate"));
        VERIFY_IS_NOT_NULL(img);

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        create_task(rtb->RenderAsync(root)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        root = safe_cast<Canvas^>(rootStackPanel->FindName(L"RootTranslateRotate"));
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"imgTranslateRotate"));

        img->Source = rtb;
        img->Width = root->ActualWidth;
        img->Height = root->ActualHeight;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Get root canvas for: TranslateSkew");
        root = safe_cast<Canvas^>(rootStackPanel->FindName(L"RootTranslateSkew"));
        VERIFY_IS_NOT_NULL(root);

        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"imgTranslateSkew"));
        VERIFY_IS_NOT_NULL(img);

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        create_task(rtb->RenderAsync(root)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        root = safe_cast<Canvas^>(rootStackPanel->FindName(L"RootTranslateSkew"));
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"imgTranslateSkew"));

        img->Source = rtb;
        img->Width = root->ActualWidth;
        img->Height = root->ActualHeight;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Get root canvas for: TranslateComposite");
        root = safe_cast<Canvas^>(rootStackPanel->FindName(L"RootTranslateComposite"));
        VERIFY_IS_NOT_NULL(root);

        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"imgTranslateComposite"));
        VERIFY_IS_NOT_NULL(img);

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        create_task(rtb->RenderAsync(root)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        root = safe_cast<Canvas^>(rootStackPanel->FindName(L"RootTranslateComposite"));
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"imgTranslateComposite"));

        img->Source = rtb;
        img->Width = root->ActualWidth;
        img->Height = root->ActualHeight;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"RenderTransformRTBFinal");
}

// Invokes RenderTargetBitmap.RenderAsync for an RTL element
void RenderTargetBitmapTests::RTLElementInternal()
{
    StackPanelTestHelper(L"RTBTests-RTLinLTR.xaml", true, false);
}

// Invokes RenderTargetBitmap.RenderAsync for an RTL element located within an RTL parent
void RenderTargetBitmapTests::RTLwithinRTLInternal()
{
    StackPanelTestHelper(L"RTBTests-RTLinRTL.xaml", true, false);
}

// Invokes RenderTargetBitmap.RenderAsync for an LTR element located within an RTL parent
void RenderTargetBitmapTests::LTRwithinRTLInternal()
{
    StackPanelTestHelper(L"RTBTests-LTRinRTL.xaml", false, false);
}

void RenderTargetBitmapTests::XamlCompositionBrushRTBInternal(bool expectCaptureAsync)
{
    StackPanelTestHelper(L"RTBTests-XamlCompositionBrush.xaml", false, true, expectCaptureAsync);
}

void RenderTargetBitmapTests::StackPanelTestHelper(
    Platform::String^ fileName,     // Name of Xaml file with content to capture as RTB
    bool expectRTL,                 // Whether RightToLeft property is set
    bool useXCB,                    // Whether solid color brushes on the Red/White/Blue rectangles are replaced with XamlCompositionBrushes
    bool expectCaptureAsync,        // Whether it uses the Composition API CaptureAsync to render to RTB which captures composition objects as well.
    int renderCallCount,            // How many times to issue the RenderAsync operation
    bool verifyIsTransparent        // If true, we expect the RTB surface to be completely transparent
)
{
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    auto renderedEvent = std::make_shared<Event>();
    auto getPixelsEvent = std::make_shared<Event>();

    RenderTargetBitmap^ rtb = nullptr;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
    IBuffer^ buffer = nullptr;
    StackPanel^ rootStackPanel = safe_cast<StackPanel^>(LoadXamlFileOnUIThread(GetResourcesPath() + fileName));
    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = rootStackPanel;

        // A XamlCompositionBrushBase- derived brush currently cannot be rendered in RTB mode, instead a solid FallbackColor should be used.
        // For this test, define XCB-based brushes wiht fallback colors that match the original red/white/blue rendering.
        if (useXCB)
        {
            XcbPurpleBrush^ xcbBlueFallback = ref new XcbPurpleBrush();
            xcbBlueFallback->FallbackColor = Microsoft::UI::Colors::Blue;

            XcbPurpleBrush^ xcbWhiteFallback = ref new XcbPurpleBrush();
            xcbWhiteFallback->FallbackColor = Microsoft::UI::Colors::White;

            XcbPurpleBrush^ xcbRedFallback = ref new XcbPurpleBrush();
            xcbRedFallback->FallbackColor = Microsoft::UI::Colors::Red;

            Microsoft::UI::Xaml::Shapes::Rectangle^ blueRectangle = safe_cast<Microsoft::UI::Xaml::Shapes::Rectangle^>(rootStackPanel->FindName(L"BlueRectangle"));
            Microsoft::UI::Xaml::Shapes::Rectangle^ whiteRectangle = safe_cast<Microsoft::UI::Xaml::Shapes::Rectangle^>(rootStackPanel->FindName(L"WhiteRectangle"));
            Microsoft::UI::Xaml::Shapes::Rectangle^ redRectangle = safe_cast<Microsoft::UI::Xaml::Shapes::Rectangle^>(rootStackPanel->FindName(L"RedRectangle"));

            blueRectangle->Fill = xcbBlueFallback;
            whiteRectangle->Fill = xcbWhiteFallback;
            redRectangle->Fill = xcbRedFallback;
        }
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        auto colors = safe_cast<FrameworkElement^>(rootStackPanel->FindName(L"colors"));
        VERIFY_IS_NOT_NULL(colors);

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        // Issue multiple renders on the same element for stress purposes if requested.
        // Only the last call will be used for comparison.  This is generally used to ensure there isn't
        // a crash or an assertion hit internally when multiple renders occur on the same element.
        while (renderCallCount > 1)
        {
            rtb->RenderAsync(colors);
            renderCallCount--;
        }

        create_task(rtb->RenderAsync(colors)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        auto colors = safe_cast<FrameworkElement^>(rootStackPanel->FindName(L"colors"));
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"img"));
        VERIFY_IS_NOT_NULL(img);

        img->Source = rtb;
        img->Width = colors->ActualWidth;
        img->Height = colors->ActualHeight;
        LOG_OUTPUT(L"colors->ActualWidth = %d, colors->ActualHeight = %d", colors->ActualWidth, colors->ActualHeight);
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"GetPixelsAsync operation completed.");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        VERIFY_IS_NOT_NULL(getPixelsCallback);
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });

    getPixelsEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Verifying bitmap content.");
        DataReader^ dataReader = DataReader::FromBuffer(buffer);
        Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
        dataReader->ReadBytes(generatedImage);
        VERIFY_ARE_EQUAL(buffer->Length, 48000u); // 100 x 120 x 4 == 48000

        if (verifyIsTransparent)
        {
            VERIFY_ARE_EQUAL(generatedImage[39 * 4], 0);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 2], 0);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 3], 0);

            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4], 0);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 2], 0);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 3], 0);

            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4], 0);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 2], 0);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 3], 0);
        }
        else if (useXCB && expectCaptureAsync)
        {
            LOG_OUTPUT(L"Pixel (0,39) expected to be purple = %d, %d, %d, %d",
                       generatedImage[39 * 4], generatedImage[39 * 4 + 1], generatedImage[39 * 4 + 2], generatedImage[39 * 4 + 3]);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4], 128);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 2], 128);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 3], 255);

            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4], 128);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 2], 128);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 3], 255);

            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4], 128);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 2], 128);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 3], 255);
        }
        else
        {
            LOG_OUTPUT(L"Pixel (0,39) expected to be %s = %d, %d, %d, %d", expectRTL ? L"red" : L"blue",
                       generatedImage[39 * 4], generatedImage[39 * 4 + 1], generatedImage[39 * 4 + 2], generatedImage[39 * 4 + 3]);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4], expectRTL ? 0 : 255);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 2], expectRTL ? 255 : 0);
            VERIFY_ARE_EQUAL(generatedImage[39 * 4 + 3], 255);

            LOG_OUTPUT(L"Pixel (60,50) expected to be white = %d, %d, %d, %d", generatedImage[(50 * 120 + 60) * 4], generatedImage[(50 * 120 + 60) * 4 + 1], generatedImage[(50 * 120 + 60) * 4 + 2], generatedImage[(50 * 120 + 60) * 4 + 3]);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4], 255);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 1], 255);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 2], 255);
            VERIFY_ARE_EQUAL(generatedImage[(50 * 120 + 60) * 4 + 3], 255);

            LOG_OUTPUT(L"Pixels (119,99) expected to be %s = %d, %d, %d, %d", expectRTL ? L"blue" : L"red",
                       generatedImage[(99 * 120 + 119) * 4], generatedImage[(99 * 120 + 119) * 4 + 1], generatedImage[(99 * 120 + 119) * 4 + 2], generatedImage[(99 * 120 + 119) * 4 + 3]);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4], expectRTL ? 255 : 0);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 1], 0);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 2], expectRTL ? 0 : 255);
            VERIFY_ARE_EQUAL(generatedImage[(99 * 120 + 119) * 4 + 3], 255);
        }
    });
}

bool RenderTargetBitmapTests::CheckPixelValue(
    Platform::Array<byte>^ imageData,
    int x,
    int y,
    int pixelStride,
    uint32_t expectedPixelValue)
{
    uint32_t actualPixelValue = *(uint32_t*)&imageData[(y * pixelStride + x) * 4];

    LOG_OUTPUT(L"Pixel (%d,%d) expected = %08lx, actual = %08lx", x, y, expectedPixelValue, actualPixelValue);

    return expectedPixelValue == actualPixelValue;
}

void RenderTargetBitmapTests::RenderToSizeInternal()
{

    const int Width = 100;
    const int Height = 48;
    int scales [] = { 100, 125, 150 };

    auto renderedEvent = std::make_shared<Event>();

    RenderTargetBitmap^ rtb = nullptr;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
    IBuffer^ buffer = nullptr;
    Border^ rootBorder = nullptr;
    RunOnUIThread([&]()
    {
        // Initialize the content to be rendered
        rootBorder = ref new Border();
        rootBorder->Width = Width;
        rootBorder->Height = Height;
        rootBorder->Background = ref new SolidColorBrush(Colors::Red);

        TestServices::WindowHelper->WindowContent = rootBorder;
    });

    TestServices::WindowHelper->WaitForIdle();

    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));
    for (int i = 0; i < ARRAYSIZE(scales); ++i)
    {
        int expectedWidth = (Width * scales[i]) / 100;
        int expectedHeight = (Height * scales[i]) / 100;

        RunOnUIThread([&]()
        {
            rtb = ref new RenderTargetBitmap();
            LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync: scale=100 width=%d height=%d", expectedWidth, expectedHeight);

            create_task(rtb->RenderAsync(rootBorder, expectedWidth, expectedHeight)).then([&renderedEvent] ()
            {
                LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
                renderedEvent->Set();
            });
        });

        renderedEvent->WaitForDefault();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(expectedWidth, rtb->PixelWidth);
            VERIFY_ARE_EQUAL(expectedHeight, rtb->PixelHeight);
        });

        TestServices::WindowHelper->WaitForIdle();
    }
}

void RenderTargetBitmapTests::ScaledRenderInternal()
{
    const float initialScale = TestServices::WindowHelper->GetCurrentWindowScale();
    const int initialScalePercentage = static_cast<int>(.5f + initialScale * 100.0f);

    LOG_OUTPUT(L"InitialScale=%f, initialScalePercentage=%d\n", initialScale, initialScalePercentage);

    const int Width = 100;
    const int Height = 48;
    const int scale = 125;

    auto setScalePercentage = [](int percentage)
    {
        RunOnUIThread([percentage]()
        {
            // This is a static method which changes the current core zoom factor and therefore can be
            // tested even if we don't have a background task.
            Platform::Object^ factory = nullptr;
            VERIFY_SUCCEEDED(::Windows::Foundation::GetActivationFactory(wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Media.Imaging.XamlRenderingBackgroundTask").Get(),
                reinterpret_cast<IInspectable**>(&factory)));
            IXamlRenderingBackgroundTaskStaticsPrivate^ factoryPrivate = dynamic_cast<IXamlRenderingBackgroundTaskStaticsPrivate^>(factory);
            VERIFY_IS_NOT_NULL(factoryPrivate);

            factoryPrivate->SetScalePercentage(percentage);
        });
    };

    auto renderedEvent = std::make_shared<Event>();

    RenderTargetBitmap^ rtb = nullptr;
    Border^ rootBorder = nullptr;

    // Attach WindowContent first so initial content-root/window DPI initialization settles before overriding scale.
    RunOnUIThread([&]()
    {
        rootBorder = ref new Border();
        rootBorder->Width = Width;
        rootBorder->Height = Height;
        rootBorder->Background = ref new SolidColorBrush(Colors::Red);

        TestServices::WindowHelper->WindowContent = rootBorder;
    });
    TestServices::WindowHelper->WaitForIdle();

    struct ScaleRestoreGuard
    {
        int percentage;
        bool active = true;
        ~ScaleRestoreGuard()
        {
            if (active)
            {
                try
                {
                    RunOnUIThread([p = percentage]()
                    {
                        Platform::Object^ factory = nullptr;
                        if (SUCCEEDED(::Windows::Foundation::GetActivationFactory(wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Media.Imaging.XamlRenderingBackgroundTask").Get(),
                            reinterpret_cast<IInspectable**>(&factory))))
                        {
                            if (auto factoryPrivate = dynamic_cast<IXamlRenderingBackgroundTaskStaticsPrivate^>(factory))
                            {
                                factoryPrivate->SetScalePercentage(p);
                            }
                        }
                    });
                }
                catch (...)
                {
                }
            }
        }
    } restoreScale{ initialScalePercentage };

    setScalePercentage(scale);
    TestServices::WindowHelper->WaitForIdle();

    // Wait boundedly for the overridden scale to propagate to XamlRoot / WindowHelper before capturing.
    const float expectedScale = static_cast<float>(scale) / 100.0f;
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        bool scaleApplied = false;
        RunOnUIThread([&]()
        {
            if (rootBorder->XamlRoot != nullptr)
            {
                scaleApplied = std::fabs(static_cast<float>(rootBorder->XamlRoot->RasterizationScale) - expectedScale) < 0.01f;
            }
        });
        if (scaleApplied || std::fabs(TestServices::WindowHelper->GetCurrentWindowScale() - expectedScale) < 0.01f)
        {
            break;
        }
        ::Sleep(50);
        TestServices::WindowHelper->WaitForIdle();
    }

    int expectedWidth = (Width * scale) / 100;
    int expectedHeight = (Height * scale) / 100;

    renderedEvent->Reset();
    RunOnUIThread([&]()
    {
        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync: scale=%d width=%d height=%d", scale, Width, Height);

        create_task(rtb->RenderAsync(rootBorder)).then([renderedEvent]()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(expectedWidth, rtb->PixelWidth);
        VERIFY_ARE_EQUAL(expectedHeight, rtb->PixelHeight);
    });

    TestServices::WindowHelper->WaitForIdle();

    expectedWidth = static_cast<int>(.5 + Width * initialScale);
    expectedHeight = static_cast<int>(.5 + Height * initialScale);

    setScalePercentage(initialScalePercentage);
    restoreScale.active = false;
    TestServices::WindowHelper->WaitForIdle();

    renderedEvent->Reset();
    RunOnUIThread([&]()
    {
        rtb = ref new RenderTargetBitmap();

        create_task(rtb->RenderAsync(rootBorder, Width, Height)).then([renderedEvent]()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(expectedWidth, rtb->PixelWidth);
        VERIFY_ARE_EQUAL(expectedHeight, rtb->PixelHeight);
    });
}

void RenderTargetBitmapTests::AncestorOpacity0Internal()
{
    StackPanelTestHelper(L"RTBTests-AncestorOpacity0.xaml");
}

void RenderTargetBitmapTests::AncestorClippedInternal()
{
    StackPanelTestHelper(L"RTBTests-AncestorClipped.xaml");
}

void RenderTargetBitmapTests::AncestorScaledTo0Internal(bool verifyIsTransparent)
{
    StackPanelTestHelper(L"RTBTests-AncestorScaledTo0.xaml", false, false, false, 1, verifyIsTransparent);
}

void RenderTargetBitmapTests::LTEOpacity0Internal()
{
    auto wh = TestServices::WindowHelper;
    auto u = TestServices::Utilities;

    u->SetMockDCompSurfaceIdMode(MockDComp::SurfaceIdMode::XmlOrder);
    auto renderedEvent = std::make_shared<Event>();

    StackPanel^ rootStackPanel;
    xaml_shapes::Rectangle^ rectangle;
    Border^ border1;
    Border^ border2;
    RenderTargetBitmap^ rtb;

    RunOnUIThread([&]()
    {
        rootStackPanel = ref new StackPanel();

        rectangle = ref new xaml_shapes::Rectangle();
        rectangle->Width = 100;
        rectangle->Height = 100;
        rectangle->Fill = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));

        border1 = ref new Border();

        border2 = ref new Border();

        border1->Child = rectangle;
        rootStackPanel->Children->Append(border1);
        rootStackPanel->Children->Append(border2);

        wh->WindowContent = rootStackPanel;
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        rtb = ref new RenderTargetBitmap();
        create_task(rtb->RenderAsync(rectangle)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });

        auto lte = wh->AddTestLTE(border1, rootStackPanel, LTEParentMode::NormalTree, false /* isAbsolutelyPositioned */);
        lte->Opacity = 0.0f;
    });
    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        ImageBrush^ brush = ref new ImageBrush();
        brush->ImageSource = rtb;
        border2->Background = brush;
        border2->Width = rtb->PixelWidth;
        border2->Height = rtb->PixelHeight;
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

void RenderTargetBitmapTests::RenderSameElementInternal()
{
    StackPanelTestHelper(L"RTBTests-Basic.xaml", false, false, false, 2);
}

void RenderTargetBitmapTests::TiledTextInternal(Microsoft::UI::Xaml::Tests::Common::DCompRendering dcompRendering)
{
    TestCleanupWrapper cleanup;
    XamlFileTestEngine engine;
    auto renderedEvent = std::make_shared<Event>();
    auto getPixelsEvent = std::make_shared<Event>();
    xaml_controls::Canvas^ canvas;
    RenderTargetBitmap^ rtb;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation;
    IBuffer^ buffer;

    // Test workflow:
    // Load markup
    // RTB target Canvas element with large TextBlock
    // Put generated RTB back into the live XAML tree
    // Generate MockDComp dump including surfaces and validate
    engine.SetDCompRenderingMode(dcompRendering);
    engine.SetXamlFilePath(GetResourcesPath() + L"RTBTests-LongTextBlock.xaml");
    engine.SetPostInitCallback([&] (xaml::FrameworkElement^ rootElement)
    {
        canvas = safe_cast<xaml_controls::Canvas^>(rootElement->FindName(L"largeCanvas"));

        rtb = ref new RenderTargetBitmap();

        create_task(rtb->RenderAsync(canvas)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });
    engine.SetPostInitWaitCallback([&] (xaml::FrameworkElement^ rootElement)
    {
        renderedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    });
    engine.SetValidationCallback([&] (xaml::FrameworkElement^ rootElement)
    {
        // Hide the primitives generated by the tiled TextBlock, we don't want or need to verify the
        // (multiple) surfaces it will produce.
        canvas->Opacity = 0;

        auto rtbCanvas = safe_cast<xaml_controls::Canvas^>(rootElement->FindName(L"rtbCanvas"));
        ImageBrush^ brush = ref new ImageBrush();
        brush->ImageSource = rtb;
        rtbCanvas->Background = brush;
        rtbCanvas->Width = rtb->PixelWidth;
        rtbCanvas->Height = rtb->PixelHeight;
    });
    engine.Execute();
}

void RenderTargetBitmapTests::BorderDiscardMaskOnResizeInternal(CacheMode^ cacheMode)
{
    const auto& wh = TestServices::WindowHelper;

    auto renderedEvent = std::make_shared<Event>();
    auto getPixelsEvent = std::make_shared<Event>();
    RenderTargetBitmap^ rtb = nullptr;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
    IBuffer^ buffer = nullptr;

    unsigned int width = 30;
    unsigned int height = 30;

    // Pick a place near the right edge. It starts half transparent, then turns fully opaque after getting a new brush,
    // then turns transparent black after the border is made wider (and that pixel is now in the center of the border).
    int x = 27;
    int y = 15;

    LOG_OUTPUT(L"[Border renders with alpha mask.]");
    Canvas^ rootCanvas;
    Border^ elem;
    RunOnUIThread([&]()
    {
        elem = ref new Border();
        elem->Width = width;
        elem->Height = height;
        elem->BorderThickness = ThicknessHelper::FromUniformLength(5);
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));

        rootCanvas = ref new Canvas();
        rootCanvas->CacheMode = cacheMode;
        rootCanvas->Children->Append(elem);
        wh->WindowContent = rootCanvas;

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"  [Invoking RenderTargetBitmap::RenderAsync.]");
        create_task(rtb->RenderAsync(elem)).then([renderedEvent]() { renderedEvent->Set(); });
    });
    renderedEvent->WaitForDefault();
    renderedEvent->Reset();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"  [Invoking RenderTargetBitmap::RenderAsync.]");
        create_task(rtb->RenderAsync(elem)).then([renderedEvent]() { renderedEvent->Set(); });
    });

    renderedEvent->WaitForDefault();
    renderedEvent->Reset();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"  [GetPixelsAsync operation completed.]");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });

    getPixelsEvent->WaitForDefault();
    getPixelsEvent->Reset();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"  [Verifying bitmap content.]");
        DataReader^ dataReader = DataReader::FromBuffer(buffer);
        Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
        dataReader->ReadBytes(generatedImage);
        VERIFY_ARE_EQUAL(buffer->Length, width * height * 4u);

        byte toVerify = 0x80;
        LOG_OUTPUT(L"toVerify = 0x%X", toVerify);

        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4] = 0x%X", generatedImage[(y * width + x) * 4]);
        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4 + 1] = 0x%X", generatedImage[(y * width + x) * 4 + 1]);
        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4 + 2] = 0x%X", generatedImage[(y * width + x) * 4 + 2]);
        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4 + 3] = 0x%X", generatedImage[(y * width + x) * 4 + 3]);

        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4], 0x00);    // bgra order
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 1], 0x00);
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 2], toVerify);    // Premultiplied
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 3], toVerify);
    });

    LOG_OUTPUT(L"[Border gets an opaque brush. No longer renders with alpha mask.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"  [Invoking RenderTargetBitmap::RenderAsync.]");
        create_task(rtb->RenderAsync(elem)).then([renderedEvent]() { renderedEvent->Set(); });
    });

    renderedEvent->WaitForDefault();
    renderedEvent->Reset();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"  [GetPixelsAsync operation completed.]");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });

    getPixelsEvent->WaitForDefault();
    getPixelsEvent->Reset();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"  [Verifying bitmap content.]");
        DataReader^ dataReader = DataReader::FromBuffer(buffer);
        Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
        dataReader->ReadBytes(generatedImage);
        VERIFY_ARE_EQUAL(buffer->Length, width * height * 4u);

        byte toVerify = 0xff;
        LOG_OUTPUT(L"toVerify = 0x%X", toVerify);

        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4] = 0x%X", generatedImage[(y * width + x) * 4]);
        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4 + 1] = 0x%X", generatedImage[(y * width + x) * 4 + 1]);
        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4 + 2] = 0x%X", generatedImage[(y * width + x) * 4 + 2]);
        LOG_OUTPUT(L"generatedImage[(y * width + x) * 4 + 3] = 0x%X", generatedImage[(y * width + x) * 4 + 3]);

        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4], 0x00);
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 1], 0x00);
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 2], toVerify);
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 3], toVerify);
    });

    LOG_OUTPUT(L"[Border gets a new size. The old alpha mask is now incorrect.]");
    RunOnUIThread([&]()
    {
        width = 60;
        elem->Width = width;
    });
    wh->WaitForIdle();

    LOG_OUTPUT(L"[Border gets a transparent brush, and renders with an alpha mask once again. The alpha mask should be updated with the new size.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"  [Invoking RenderTargetBitmap::RenderAsync.]");
        create_task(rtb->RenderAsync(elem)).then([renderedEvent]() { renderedEvent->Set(); });
    });

    renderedEvent->WaitForDefault();
    renderedEvent->Reset();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"  [GetPixelsAsync operation completed.]");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });

    getPixelsEvent->WaitForDefault();
    getPixelsEvent->Reset();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"  [Verifying bitmap content.]");
        DataReader^ dataReader = DataReader::FromBuffer(buffer);
        Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
        dataReader->ReadBytes(generatedImage);
        VERIFY_ARE_EQUAL(buffer->Length, width * height * 4u);

        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4], 0);
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 1], 0);
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 2], 0);
        VERIFY_ARE_EQUAL(generatedImage[(y * width + x) * 4 + 3], 0);
    });
}

void RenderTargetBitmapTests::RTB0SizeInternal()
{
    TestCleanupWrapper cleanup;

    auto renderedEvent = std::make_shared<Event>();
    auto getPixelsEvent = std::make_shared<Event>();

    RenderTargetBitmap^ rtb = nullptr;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
    IBuffer^ buffer = nullptr;

    XamlFileTestEngine engine;
    engine.SetMockDCompVerificationEnabled(false);
    engine.SetXamlFilePath(GetResourcesPath() + L"RTBTests-Element0Size.xaml");
    engine.SetPostInitCallback([&] (xaml::FrameworkElement^ rootElement)
    {
        auto uiElement = safe_cast<xaml::UIElement^>(rootElement->FindName(L"grid"));

        rtb = ref new RenderTargetBitmap();

        create_task(rtb->RenderAsync(uiElement)).then([&renderedEvent] ()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });
    engine.SetPostInitWaitCallback([&] (xaml::FrameworkElement^ rootElement)
    {
        renderedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    });
    engine.Execute();

    // Get the pixels back and make sure it has no pixel data.
    RunOnUIThread([&] ()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent] (wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"GetPixelsAsync operation completed.");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        VERIFY_IS_NOT_NULL(getPixelsCallback);
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });
    getPixelsEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&] ()
    {
        LOG_OUTPUT(L"Verifying empty bitmap content.");
        DataReader^ dataReader = DataReader::FromBuffer(buffer);
        Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
        dataReader->ReadBytes(generatedImage);
        VERIFY_ARE_EQUAL(buffer->Length, 0u);
    });
    TestServices::WindowHelper->WaitForIdle();
}

void RenderTargetBitmapTests::BasicRenderTargetBitmapWithDebugDevice()
{
    RuntimeEnabledFeatureOverride featureUseDebugD3DDevice(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableDebugD3DDevice, true);
    BasicRenderTargetBitmapWUCFull();
}

void RenderTargetBitmapTests::BasicRenderTargetBitmapWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    BasicRenderTargetBitmapInternal();
}

void RenderTargetBitmapTests::PopupChildRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    PopupChildRTBInternal();
}

void RenderTargetBitmapTests::PopupRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    PopupRTBInternal();
}

void RenderTargetBitmapTests::RenderScrollViewerBitmapWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RenderScrollViewerBitmapInternal();
}

void RenderTargetBitmapTests::PanAfterRenderScrollViewerBitmapWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    PanAfterRenderScrollViewerBitmapInternal();
}

void RenderTargetBitmapTests::RenderTransformRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RenderTransformRTBInternal();
}

void RenderTargetBitmapTests::RTLElementWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RTLElementInternal();
}

void RenderTargetBitmapTests::RTLwithinRTLWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RTLwithinRTLInternal();
}

void RenderTargetBitmapTests::LTRwithinRTLWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    LTRwithinRTLInternal();
}

void RenderTargetBitmapTests::RenderToSizeWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RenderToSizeInternal();
}

void RenderTargetBitmapTests::ScaledRenderWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
    ScaledRenderInternal();
}

void RenderTargetBitmapTests::BorderDiscardMaskOnResizeWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    BorderDiscardMaskOnResizeInternal(nullptr);
}

void RenderTargetBitmapTests::BorderDiscardMaskOnResizeBitmapCacheWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    CacheMode^ cacheMode;
    RunOnUIThread([&]() { cacheMode = ref new BitmapCache(); });

    // RTB'ing a child of BitmapCache should be the same as without BitmapCache now, since BitmapCache is a no-op.
    BorderDiscardMaskOnResizeInternal(cacheMode);
}

void RenderTargetBitmapTests::XamlCompositionBrushRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    XamlCompositionBrushRTBInternal(true /* expectCaptureAsync */);
}

void RenderTargetBitmapTests::AncestorOpacity0WUCFull()
{
    // Leak: PVLStaggerFunction is leaked, resulting in 75KB of leaked memory
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();

    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    AncestorOpacity0Internal();
}

void RenderTargetBitmapTests::AncestorClippedWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    AncestorClippedInternal();
}

void RenderTargetBitmapTests::AncestorScaledTo0WUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    // RTB'ing the child of an element scaled down to 0 in SpriteVisuals mode is expected to produce a completely transparent bitmap.
    AncestorScaledTo0Internal(true /* verifyIsTransparent */);
}

void RenderTargetBitmapTests::LTEOpacity0WUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    LTEOpacity0Internal();
}

void RenderTargetBitmapTests::RenderSameElementWUCFull()
{
    // - This bug is tracking the investigation of all StackPanelTestHelper related tests reporting leaks.
    //                It is highly suspected it is a test issue and the StackPanelTestHelper has been around for a while.
    //                The new test leak detection mechanism may have discovered a test leak that has gone undetected.
    TestServices::ErrorHandlingHelper->IgnoreLeaksForTest();

    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RenderSameElementInternal();
}

void RenderTargetBitmapTests::TiledTextWUCFull()
{
    TiledTextInternal(DCompRendering::WUCCompleteSynchronousCompTree);
}

void RenderTargetBitmapTests::RTBFirstFailWUCFull()
{
    // This test just checks for crash based on the conditions for a known issue
    TestCleanupWrapper cleanup;
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    auto renderedEvent = std::make_shared<Event>();
    RenderTargetBitmap^ rtb = nullptr;

    XamlFileTestEngine engine;
    engine.SetMockDCompVerificationEnabled(false);
    engine.SetXamlFilePath(GetResourcesPath() + L"RTBTests-AncestorCollapsed.xaml");
    engine.SetPostInitCallback([&] (xaml::FrameworkElement^ rootElement)
    {
        auto uiElement = safe_cast<xaml::UIElement^>(rootElement->FindName(L"rect"));

        rtb = ref new RenderTargetBitmap();

        create_task(rtb->RenderAsync(uiElement)).then([&renderedEvent] (Concurrency::task<void> renderAsyncTask)
        {
            // It is expected in this scenario for there to be a FailRender and thus an exception due to an ancestor element
            // of the RTB target being collapsed.  This test is meant to ensure this scenario doesn't crash.
            VERIFY_THROWS_WINRT(renderAsyncTask.get(), Platform::Exception^, L"RenderAsync threw an exception as expected");

            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });
    engine.SetPostInitWaitCallback([&] (xaml::FrameworkElement^ rootElement)
    {
        renderedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    });
    engine.Execute();
}

void RenderTargetBitmapTests::RTB0SizeWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RTB0SizeInternal();
}

void RenderTargetBitmapTests::FontIconSizeToContentRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    FontIconSizeToContentInternal();
}

void RenderTargetBitmapTests::FontIconLargerThanIconRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    FontIconLargerThanIconInternal();
}

void RenderTargetBitmapTests::FontIconEllipsisRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    FontIconEllipsisInternal();
}

void RenderTargetBitmapTests::BitmapIconSizeToContentRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    BitmapIconSizeToContentInternal();
}

void RenderTargetBitmapTests::BitmapIconLargerThanIconRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    BitmapIconLargerThanIconInternal();
}

void RenderTargetBitmapTests::EllipseTest()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    uint32_t red = RgbaToUint32(255, 0, 0, 255);
    uint32_t blue = RgbaToUint32(0, 0, 255, 255);
    uint32_t yellow = RgbaToUint32(0, 255, 255, 255);

    TestShapeInternal(L"ShapeTests-Ellipse.xaml", [&](Platform::Array<uint32_t>^ buffer, int w, int h)
    {
        VERIFY_ARE_EQUAL(w, 100);
        VERIFY_ARE_EQUAL(h, 100);

        // Verify if the top left pixel is red
        VERIFY_ARE_EQUAL(buffer[PixelIndex(0, 0, w)], red);

        // Verify if the top left (NW) pixel outside of the ellipse stroke is red
        VERIFY_ARE_EQUAL(buffer[PixelIndex(13, 13, w)], red);

        // Verify if the top left (NW) pixel inside of the ellipse stroke (outer edge) is blue
        VERIFY_ARE_EQUAL(buffer[PixelIndex(15, 15, w)], blue);

        // Verify if the top left (NW) pixel inside of the ellipse stroke (inner edge) is blue
        VERIFY_ARE_EQUAL(buffer[PixelIndex(20, 20, w)], blue);

        // Verify if the top left (NW) pixel outside of the ellipse stroke (inner edge) is yellow (ellipse fill color)
        VERIFY_ARE_EQUAL(buffer[PixelIndex(23, 23, w)], yellow);

        // Verify if the center pixel is yellow
        VERIFY_ARE_EQUAL(buffer[PixelIndex(50, 50, w)], yellow);
    });
}

void RenderTargetBitmapTests::LineTest()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    uint32_t red = RgbaToUint32(255, 0, 0, 255);
    uint32_t blue = RgbaToUint32(0, 0, 255, 255);

    TestShapeInternal(L"ShapeTests-Line.xaml", [&](Platform::Array<uint32_t>^ buffer, int w, int h)
    {
        VERIFY_ARE_EQUAL(w, 100);
        VERIFY_ARE_EQUAL(h, 100);

        //Point just outside of the stroke, first row
        VERIFY_ARE_EQUAL(buffer[PixelIndex(9, 0, w)], red);

        //Point on the stroke which should be fully opaque (when using composition / re-rasterized)
        VERIFY_ARE_EQUAL(buffer[PixelIndex(7, 0, w)], blue);

        //Point in the middle of the screen, should be covered by the path and be fully opaque
        VERIFY_ARE_EQUAL(buffer[PixelIndex(50, 50, w)], blue);
    });
}

void RenderTargetBitmapTests::PathTest()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    uint32_t red = RgbaToUint32(255, 0, 0, 255);
    uint32_t blue = RgbaToUint32(0, 0, 255, 255);

    TestShapeInternal(L"ShapeTests-Path.xaml", [&](Platform::Array<uint32_t>^ buffer, int w, int h)
    {
        VERIFY_ARE_EQUAL(w, 100);
        VERIFY_ARE_EQUAL(h, 100);

        //Point just outside of the stroke, first row
        VERIFY_ARE_EQUAL(buffer[PixelIndex(9, 0, w)], red);

        //Point on the stroke which should be fully opaque (when using composition / re-rasterized)
        VERIFY_ARE_EQUAL(buffer[PixelIndex(7, 0, w)], blue);

        //Point in the middle of the screen, should be covered by the path and be fully opaque
        VERIFY_ARE_EQUAL(buffer[PixelIndex(50, 50, w)], blue);

    });
}

unsigned int RenderTargetBitmapTests::PixelIndex(unsigned int x, unsigned int y, unsigned int w)
{
    return (y * w) + x;
}

uint32_t RenderTargetBitmapTests::RgbaToUint32(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return r << 24 | g << 16 | b << 8 | a;
}

void RenderTargetBitmapTests::TestShapeInternal(Platform::String^ fileName, std::function<void(Platform::Array<uint32_t>^, int, int)> verifyFunc)
{
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(100, 100));

    auto renderedEvent = std::make_shared<Event>();
    auto getPixelsEvent = std::make_shared<Event>();

    RenderTargetBitmap^ rtb = nullptr;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
    IBuffer^ buffer = nullptr;

    StackPanel^ rootStackPanel = safe_cast<StackPanel^>(LoadXamlFileOnUIThread(GetResourcesPath() + fileName));

    TestServices::WindowHelper->WaitForIdle();

    FrameworkElement^ gridElement = nullptr;
    Storyboard^ animation = nullptr;

    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = rootStackPanel;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        gridElement = safe_cast<FrameworkElement^>(rootStackPanel->FindName(L"gridParent"));
        VERIFY_IS_NOT_NULL(gridElement);

        animation = safe_cast<Storyboard^>(gridElement->FindName(L"shapeAnimation"));
        VERIFY_IS_NOT_NULL(animation);

        animation->Begin();
    });

    TestServices::WindowHelper->SynchronouslyTickUIThread(3);

    auto h = 0;
    auto w = 0;

    RunOnUIThread([&]()
    {
        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        create_task(rtb->RenderAsync(gridElement)).then([&renderedEvent]()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");

            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        h = rtb->PixelHeight;
        w = rtb->PixelWidth;

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"GetPixelsAsync operation completed.");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        VERIFY_IS_NOT_NULL(getPixelsCallback);
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });

    getPixelsEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        animation->Stop();
    });

    RunOnUIThread([&]()
    {
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"img"));
        VERIFY_IS_NOT_NULL(img);

        img->Source = rtb;
        img->Width = gridElement->ActualWidth;
        img->Height = gridElement->ActualHeight;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Verifying bitmap content.");
        DataReader^ dataReader = DataReader::FromBuffer(buffer);
        Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
        dataReader->ReadBytes(generatedImage);

        Platform::Array<uint32_t>^ rgbPixels = ref new Platform::Array<uint32_t>(buffer->Length / 4);
        for (unsigned int i = 0; i < buffer->Length / 4; i++)
        {
            rgbPixels[i / 4] = RgbaToUint32(generatedImage[0 + i], generatedImage[1 + i], generatedImage[2 + i], generatedImage[3 + i]);
        }

        verifyFunc(rgbPixels, w, h);
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
}

void RenderTargetBitmapTests::RasterizationScale()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    const auto& wh = TestServices::WindowHelper;
    const auto& u = TestServices::Utilities;

    Canvas^ root;
    RenderTargetBitmap^ rtb;
    auto renderedEvent = std::make_shared<Event>();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> Setting up tree.");

        xaml_shapes::Ellipse^ ellipse = ref new xaml_shapes::Ellipse();
        ellipse->Width = 50;
        ellipse->Height = 50;
        ellipse->Fill = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(255, 0, 0, 0));
        ellipse->RasterizationScale = 0.1f;

        xaml_shapes::Ellipse^ ellipse2 = ref new xaml_shapes::Ellipse();
        ellipse2->Width = 50;
        ellipse2->Height = 50;
        ellipse2->Fill = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(255, 0, 0, 0));

        Canvas^ target = ref new Canvas();
        target->Children->Append(ellipse);
        target->Children->Append(ellipse2);
        Canvas::SetLeft(ellipse2, 50);

        root = ref new Canvas();
        root->Children->Append(target);
        wh->WindowContent = root;

        LOG_OUTPUT(L"> Invoking RenderTargetBitmap::RenderAsync.");

        rtb = ref new RenderTargetBitmap();
        create_task(rtb->RenderAsync(target)).then([&renderedEvent]()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");

            renderedEvent->Set();
        });
    });
    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> Putting RTB back in the tree.");

        xaml_controls::Image^ image = ref new xaml_controls::Image();
        image->Source = rtb;

        root->Children->Clear();
        root->Children->Append(image);
    });
    wh->WaitForIdle();

    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

//------------------------------------------------------------------------
//
// Helper method for testing RenderTargetBitmap with icon elements.
// Renders an icon element to a RenderTargetBitmap and verifies the result
// is non-empty (contains at least some non-transparent pixels).
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::IconElementTestHelper(
    Platform::String^ fileName,
    Platform::String^ iconElementName,
    int expectedWidth,
    int expectedHeight,
    bool verifyNonEmpty)
{
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    auto renderedEvent = std::make_shared<Event>();
    auto getPixelsEvent = std::make_shared<Event>();

    RenderTargetBitmap^ rtb = nullptr;
    wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
    IBuffer^ buffer = nullptr;
    StackPanel^ rootStackPanel = safe_cast<StackPanel^>(LoadXamlFileOnUIThread(GetResourcesPath() + fileName));

    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = rootStackPanel;
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        auto iconElement = safe_cast<FrameworkElement^>(rootStackPanel->FindName(iconElementName));
        VERIFY_IS_NOT_NULL(iconElement);

        rtb = ref new RenderTargetBitmap();
        LOG_OUTPUT(L"Invoking RenderTargetBitmap::RenderAsync.");

        create_task(rtb->RenderAsync(iconElement)).then([&renderedEvent]()
        {
            LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed.");
            renderedEvent->Set();
        });
    });

    renderedEvent->WaitForDefault();

    RunOnUIThread([&]()
    {
        auto iconElement = safe_cast<FrameworkElement^>(rootStackPanel->FindName(iconElementName));
        Image^ img = safe_cast<Image^>(rootStackPanel->FindName(L"img"));
        VERIFY_IS_NOT_NULL(img);

        img->Source = rtb;
        img->Width = iconElement->ActualWidth;
        img->Height = iconElement->ActualHeight;
        LOG_OUTPUT(L"iconElement->ActualWidth = %f, iconElement->ActualHeight = %f", iconElement->ActualWidth, iconElement->ActualHeight);
    });

    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        getPixelsAsyncOperation = rtb->GetPixelsAsync();

        auto getPixelsCallback = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
            [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
        {
            LOG_OUTPUT(L"GetPixelsAsync operation completed.");
            buffer = operation->GetResults();
            getPixelsEvent->Set();
        });
        VERIFY_IS_NOT_NULL(getPixelsCallback);
        getPixelsAsyncOperation->Completed = getPixelsCallback;
    });

    getPixelsEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"Verifying bitmap content.");
        LOG_OUTPUT(L"RTB PixelWidth = %d, RTB PixelHeight = %d", rtb->PixelWidth, rtb->PixelHeight);

        // Verify the RTB has non-zero dimensions
        VERIFY_IS_GREATER_THAN(rtb->PixelWidth, 0);
        VERIFY_IS_GREATER_THAN(rtb->PixelHeight, 0);
        VERIFY_ARE_EQUAL(rtb->PixelWidth, expectedWidth);
        VERIFY_ARE_EQUAL(rtb->PixelHeight, expectedHeight);

        if (verifyNonEmpty)
        {
            DataReader^ dataReader = DataReader::FromBuffer(buffer);
            Platform::Array<byte>^ generatedImage = ref new Platform::Array<byte>(buffer->Length);
            dataReader->ReadBytes(generatedImage);

            // Verify that the bitmap contains at least some non-transparent pixels
            // This confirms that the icon was actually rendered
            bool foundNonTransparentPixel = false;
            for (unsigned int i = 3; i < buffer->Length; i += 4)  // Check alpha channel
            {
                if (generatedImage[i] > 0)
                {
                    foundNonTransparentPixel = true;
                    break;
                }
            }
            VERIFY_IS_TRUE(foundNonTransparentPixel, L"RTB should contain non-transparent pixels");
        }
    });
}

//------------------------------------------------------------------------
//
// FontIcon size-to-content test
// Tests RenderTargetBitmap.RenderAsync for a FontIcon that sizes itself
// based on its FontSize.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::FontIconSizeToContentInternal()
{
    IconElementTestHelper(L"RTBTests-FontIcon-SizeToContent.xaml", L"fontIcon", 32, 32);
}

//------------------------------------------------------------------------
//
// FontIcon explicit size larger than icon test
// Tests RenderTargetBitmap.RenderAsync for a FontIcon with explicit
// Width/Height larger than the glyph.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::FontIconLargerThanIconInternal()
{
    // Note: The expectedHeight=24 here is a change in behavior from before the new FontIcon
    // implementation which doesn't add the extra Grid: RenderTargetBitmap will now tightly fit
    // the height of FontIcon's TextBlock instead of including the full bounds of the TextBlock
    // which the Grid forced in the old implementation.
    // FUTURE: It seems like a bug that RTB is fitting to only the rendered height but using the
    // full width including the left and right padding. In the future, consider changing this to
    // be consistent and fit to either the full bounds or the rendered bounds in both dimensions.
    IconElementTestHelper(L"RTBTests-FontIcon-LargerThanIcon.xaml", L"fontIcon", 100, 24);
}

//------------------------------------------------------------------------
//
// FontIcon ellipsis (odd-sized glyph) test
// Tests RenderTargetBitmap.RenderAsync for a FontIcon with an ellipsis
// glyph which may have a different width/height ratio.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::FontIconEllipsisInternal()
{
    IconElementTestHelper(L"RTBTests-FontIcon-Ellipsis.xaml", L"fontIcon", 20, 20);
}

//------------------------------------------------------------------------
//
// BitmapIcon size-to-content test
// Tests RenderTargetBitmap.RenderAsync for a BitmapIcon that sizes itself
// based on its source image.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::BitmapIconSizeToContentInternal()
{
    IconElementTestHelper(L"RTBTests-BitmapIcon-SizeToContent.xaml", L"bitmapIcon", 80, 80);
}

//------------------------------------------------------------------------
//
// BitmapIcon explicit size larger than source test
// Tests RenderTargetBitmap.RenderAsync for a BitmapIcon with explicit
// Width/Height larger than the source image.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::BitmapIconLargerThanIconInternal()
{
    IconElementTestHelper(L"RTBTests-BitmapIcon-LargerThanIcon.xaml", L"bitmapIcon", 150, 150);
}

namespace
{
    // Pixels captured with RenderTargetBitmap, as little-endian BGRA uint32 values, with lookup in logical coordinates.
    struct CapturedPixels
    {
        int pixelWidth = 0;
        int pixelHeight = 0;
        double scale = 1.0;
        std::vector<uint32_t> pixels;

        uint32_t At(int x, int y) const
        {
            const int px = static_cast<int>(x * scale);
            const int py = static_cast<int>(y * scale);

            // Fail cleanly instead of reading outside the captured bitmap if it is smaller than expected.
            const bool isInBitmap = px >= 0 && px < pixelWidth && py >= 0 && py < pixelHeight &&
                static_cast<size_t>(py) * pixelWidth + px < pixels.size();
            if (!isInBitmap)
            {
                LOG_OUTPUT(L"Pixel (%d, %d) maps to (%d, %d), outside the %d x %d capture", x, y, px, py, pixelWidth, pixelHeight);
            }
            VERIFY_IS_TRUE(isInBitmap);
            if (!isInBitmap)
            {
                return 0;
            }

            const uint32_t value = pixels[static_cast<size_t>(py) * pixelWidth + px];
            LOG_OUTPUT(L"Pixel (%d, %d) = %08x", x, y, value);
            return value;
        }
    };

    const uint32_t c_redPixel = 0xFFFF0000;
    const uint32_t c_greenPixel = 0xFF00FF00;

    // Renders element (of the given logical width) with RenderTargetBitmap and reads its pixels back.
    // Completion handlers only capture shared state by value, record failures and cancellation in it, and always
    // signal; the results are verified on the test thread.
    CapturedPixels CaptureElementPixels(UIElement^ element, double logicalWidth)
    {
        struct RenderState
        {
            std::shared_ptr<Event> renderedEvent = std::make_shared<Event>();
            std::shared_ptr<Event> getPixelsEvent = std::make_shared<Event>();
            HRESULT renderResult = E_PENDING;
            wf::AsyncStatus getPixelsStatus = wf::AsyncStatus::Started;
            HRESULT getPixelsResult = E_PENDING;
            IBuffer^ buffer = nullptr;
        };
        auto state = std::make_shared<RenderState>();
        RenderTargetBitmap^ rtb = nullptr;

        RunOnUIThread([&]()
        {
            rtb = ref new RenderTargetBitmap();
            try
            {
                create_task(rtb->RenderAsync(element)).then([state](concurrency::task<void> renderTask)
                {
                    HRESULT hr = S_OK;
                    try
                    {
                        renderTask.get();
                    }
                    catch (Platform::Exception^ e)
                    {
                        hr = e->HResult;
                    }
                    catch (const concurrency::task_canceled&)
                    {
                        hr = HRESULT_FROM_WIN32(ERROR_CANCELLED);
                    }
                    catch (...)
                    {
                        hr = E_FAIL;
                    }
                    LOG_OUTPUT(L"RenderTargetBitmap::RenderAsync completed: 0x%08x.", hr);
                    state->renderResult = hr;
                    state->renderedEvent->Set();
                });
            }
            catch (Platform::Exception^ e)
            {
                state->renderResult = e->HResult;
                state->renderedEvent->Set();
            }
        });
        state->renderedEvent->WaitForDefault();
        VERIFY_SUCCEEDED(state->renderResult);

        RunOnUIThread([&]()
        {
            try
            {
                auto getPixelsAsyncOperation = rtb->GetPixelsAsync();
                getPixelsAsyncOperation->Completed = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
                    [state](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus status)
                {
                    HRESULT hr = S_OK;
                    try
                    {
                        if (status == wf::AsyncStatus::Completed)
                        {
                            state->buffer = operation->GetResults();
                        }
                        else if (status == wf::AsyncStatus::Error)
                        {
                            hr = operation->ErrorCode.Value;
                        }
                        else
                        {
                            hr = HRESULT_FROM_WIN32(ERROR_CANCELLED);
                        }
                    }
                    catch (Platform::Exception^ e)
                    {
                        hr = e->HResult;
                    }
                    catch (...)
                    {
                        hr = E_FAIL;
                    }
                    LOG_OUTPUT(L"GetPixelsAsync operation completed: status %d, 0x%08x.", static_cast<int>(status), hr);
                    state->getPixelsStatus = status;
                    state->getPixelsResult = hr;
                    state->getPixelsEvent->Set();
                });
            }
            catch (Platform::Exception^ e)
            {
                state->getPixelsResult = e->HResult;
                state->getPixelsEvent->Set();
            }
        });
        state->getPixelsEvent->WaitForDefault();
        VERIFY_SUCCEEDED(state->getPixelsResult);
        VERIFY_ARE_EQUAL(wf::AsyncStatus::Completed, state->getPixelsStatus);

        CapturedPixels result;
        RunOnUIThread([&]()
        {
            result.pixelWidth = rtb->PixelWidth;
            result.pixelHeight = rtb->PixelHeight;
            result.scale = result.pixelWidth / logicalWidth;
            LOG_OUTPUT(L"RenderTargetBitmap size: %d x %d", result.pixelWidth, result.pixelHeight);
            VERIFY_IS_GREATER_THAN(result.pixelWidth, 0);

            IBuffer^ buffer = state->buffer;
            VERIFY_IS_NOT_NULL(buffer);
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(result.pixelWidth * result.pixelHeight * 4), buffer->Length);

            Platform::Array<byte>^ bytes = ref new Platform::Array<byte>(buffer->Length);
            DataReader::FromBuffer(buffer)->ReadBytes(bytes);
            result.pixels.resize(buffer->Length / 4);
            memcpy(result.pixels.data(), bytes->Data, buffer->Length);
            rtb = nullptr;
        });

        return result;
    }
}

//------------------------------------------------------------------------
//
// Captures a 200x200 green Grid containing a Grid rotated by 30 degrees around its center, which has a clip,
// and inside it a red Border with a smaller clip. The red square (the inner clip) must appear rotated in the
// bitmap, i.e. the clips are transformed together with the content.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::RotatedNestedClipsRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    Grid^ host = nullptr;
    RunOnUIThread([&]()
    {
        host = safe_cast<Grid^>(XamlReader::Load(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
            L"  <Grid Width='200' Height='200' RenderTransformOrigin='0.5,0.5'>"
            L"    <Grid.RenderTransform><RotateTransform Angle='30'/></Grid.RenderTransform>"
            L"    <Grid.Clip><RectangleGeometry Rect='20,20,160,160'/></Grid.Clip>"
            L"    <Border Width='200' Height='200' Background='#FFFF0000'>"
            L"      <Border.Clip><RectangleGeometry Rect='60,60,80,80'/></Border.Clip>"
            L"    </Border>"
            L"  </Grid>"
            L"</Grid>"));
        TestServices::WindowHelper->WindowContent = host;
    });
    TestServices::WindowHelper->WaitForIdle();

    const CapturedPixels captured = CaptureElementPixels(host, 200.0);
    VERIFY_ARE_EQUAL(captured.pixelWidth, captured.pixelHeight);

    // The center is inside both clips.
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(100, 100));

    // Inside the rotated inner clip, but outside the unrotated square 60..140.
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(147, 87));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(53, 113));

    // Inside the unrotated square 60..140, but outside the rotated inner clip.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(62, 62));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(138, 138));

    // Corners of the host are outside every clip.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(3, 3));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(196, 196));

    RunOnUIThread([&]()
    {
        host = nullptr;
    });
}

//------------------------------------------------------------------------
//
// Captures a 200x200 green Grid containing a red Border that is clipped to its left half (0..100) and moved
// 50 px to the right by a Matrix3DProjection. The clip is in the Border's local space, so the red band must
// appear at 50..150 in the bitmap.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::ProjectedClippedRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    Grid^ host = nullptr;
    RunOnUIThread([&]()
    {
        host = safe_cast<Grid^>(XamlReader::Load(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
            L"  <Border x:Name='projected' Width='200' Height='200' Background='#FFFF0000'>"
            L"    <Border.Clip><RectangleGeometry Rect='0,0,100,200'/></Border.Clip>"
            L"  </Border>"
            L"</Grid>"));

        auto projection = ref new Matrix3DProjection();
        projection->ProjectionMatrix = Media3D::Matrix3DHelper::FromElements(
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            50, 0, 0, 1);
        safe_cast<Border^>(host->FindName(L"projected"))->Projection = projection;

        TestServices::WindowHelper->WindowContent = host;
    });
    TestServices::WindowHelper->WaitForIdle();

    const CapturedPixels captured = CaptureElementPixels(host, 200.0);
    VERIFY_ARE_EQUAL(captured.pixelWidth, captured.pixelHeight);

    // The clipped band (0..100) is translated to 50..150.
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(54, 100));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(100, 20));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(146, 180));

    // Left of the band: the original position of the clipped content, now uncovered.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(20, 100));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(46, 100));

    // Right of the band: the Border's own right half is clipped away.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(154, 100));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(190, 100));

    RunOnUIThread([&]()
    {
        host = nullptr;
    });
}

//------------------------------------------------------------------------
//
// Captures a 200x200 green Grid containing a Grid scaled by (2, 1) with a clip, and inside it a red Border with
// another clip. Neither element needs its own composition node (the scale is axis aligned), so both clips are
// accumulated and intersected in the same transform-and-clip frame. In host coordinates:
//   outer clip  Rect(10,20,70,120) * scale (2,1)  ->  x 20..160, y 20..140
//   inner clip  Rect(40,60,50,120) * scale (2,1)  ->  x 80..180, y 60..180
//   intersection                                  ->  x 80..160, y 60..140
// Only the intersection is red.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::NestedAxisAlignedClipsRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    Grid^ host = nullptr;
    RunOnUIThread([&]()
    {
        host = safe_cast<Grid^>(XamlReader::Load(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
            L"  <Grid Width='100' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <Grid.RenderTransform><ScaleTransform ScaleX='2' ScaleY='1'/></Grid.RenderTransform>"
            L"    <Grid.Clip><RectangleGeometry Rect='10,20,70,120'/></Grid.Clip>"
            L"    <Border Width='100' Height='200' Background='#FFFF0000'>"
            L"      <Border.Clip><RectangleGeometry Rect='40,60,50,120'/></Border.Clip>"
            L"    </Border>"
            L"  </Grid>"
            L"</Grid>"));
        TestServices::WindowHelper->WindowContent = host;
    });
    TestServices::WindowHelper->WaitForIdle();

    const CapturedPixels captured = CaptureElementPixels(host, 200.0);
    VERIFY_ARE_EQUAL(captured.pixelWidth, captured.pixelHeight);

    // Inside both clips.
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(120, 100));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(84, 64));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(156, 136));

    // Inside the outer clip only.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(40, 100));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(76, 100));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(120, 30));

    // Inside the inner clip only.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(170, 100));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(120, 160));

    // Outside both clips.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(5, 5));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(190, 190));

    RunOnUIThread([&]()
    {
        host = nullptr;
    });
}

namespace
{
    // Loads the markup as the window content, waits for it to render and captures it (200 x 200 logical pixels).
    CapturedPixels LoadAndCapture200(Platform::String^ markup)
    {
        Grid^ host = nullptr;
        RunOnUIThread([&]()
        {
            host = safe_cast<Grid^>(XamlReader::Load(markup));
            TestServices::WindowHelper->WindowContent = host;
        });
        TestServices::WindowHelper->WaitForIdle();

        CapturedPixels captured = CaptureElementPixels(host, 200.0);
        VERIFY_ARE_EQUAL(captured.pixelWidth, captured.pixelHeight);

        RunOnUIThread([&]()
        {
            host = nullptr;
        });
        return captured;
    }
}

//------------------------------------------------------------------------
//
// A red 100x100 Rectangle at (50,50) rotated by 45 degrees around its center (a diamond with its corners 70.7 px
// from (100,100)), with a Clip of its own bounds, inside a Border with an axis-aligned Clip. The Border clip
// contains the diamond, is contained in it, cuts it in half or misses it; only the intersection is red.
// Then a 200x200 Rectangle that is layout-clipped to its 100x100 parent and has a Clip rotated by 45 degrees around
// (60,60) (a diamond with corners 84.9 px from (60,60)): only the part of the diamond inside the parent is red.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::RotatedChildInClippedParentRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    struct PixelExpectation
    {
        int x;
        int y;
        uint32_t color;
    };
    struct ParentClipCase
    {
        const wchar_t* description;
        const wchar_t* parentClip;
        std::vector<PixelExpectation> pixels;
    };
    const ParentClipCase cases[] =
    {
        { L"parent clip contains the diamond", L"0,0,200,200", {
            { 100, 100, c_redPixel }, { 60, 100, c_redPixel }, { 140, 100, c_redPixel }, { 100, 45, c_redPixel },
            { 40, 40, c_greenPixel }, { 160, 160, c_greenPixel } } },
        { L"parent clip inside the diamond", L"90,90,20,20", {
            { 100, 100, c_redPixel }, { 93, 107, c_redPixel },
            { 80, 100, c_greenPixel }, { 100, 120, c_greenPixel }, { 60, 100, c_greenPixel } } },
        { L"parent clip cuts the diamond in half", L"0,0,100,200", {
            { 60, 100, c_redPixel }, { 90, 50, c_redPixel },
            { 130, 100, c_greenPixel }, { 110, 150, c_greenPixel }, { 40, 40, c_greenPixel } } },
        { L"parent clip misses the diamond", L"0,0,20,20", {
            { 100, 100, c_greenPixel }, { 60, 100, c_greenPixel }, { 10, 10, c_greenPixel } } },
    };

    for (const auto& parentClipCase : cases)
    {
        LOG_OUTPUT(L"Case: %s", parentClipCase.description);
        const CapturedPixels captured = LoadAndCapture200(ref new Platform::String(
            (std::wstring(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
                L"  <Border Width='200' Height='200'>"
                L"    <Border.Clip><RectangleGeometry Rect='") + parentClipCase.parentClip + L"'/></Border.Clip>"
                L"    <Rectangle Width='100' Height='100' Margin='50,50,0,0' HorizontalAlignment='Left' VerticalAlignment='Top' Fill='#FFFF0000'>"
                L"      <Rectangle.RenderTransform><RotateTransform Angle='45' CenterX='50' CenterY='50'/></Rectangle.RenderTransform>"
                L"      <Rectangle.Clip><RectangleGeometry Rect='0,0,100,100'/></Rectangle.Clip>"
                L"    </Rectangle>"
                L"  </Border>"
                L"</Grid>").c_str()));

        for (const auto& pixel : parentClipCase.pixels)
        {
            VERIFY_ARE_EQUAL(pixel.color, captured.At(pixel.x, pixel.y));
        }
    }

    LOG_OUTPUT(L"Case: rotated clip on a layout-clipped element");
    const CapturedPixels captured = LoadAndCapture200(
        L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
        L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
        L"  <Grid Width='100' Height='100' HorizontalAlignment='Left' VerticalAlignment='Top'>"
        L"    <Rectangle Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Fill='#FFFF0000'>"
        L"      <Rectangle.Clip>"
        L"        <RectangleGeometry Rect='0,0,120,120'>"
        L"          <RectangleGeometry.Transform><RotateTransform Angle='45' CenterX='60' CenterY='60'/></RectangleGeometry.Transform>"
        L"        </RectangleGeometry>"
        L"      </Rectangle.Clip>"
        L"    </Rectangle>"
        L"  </Grid>"
        L"</Grid>");

    // Inside the rotated clip and the parent.
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(60, 60));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(95, 60));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(92, 92));

    // Inside the parent, outside the rotated clip (the corners of the unrotated clip).
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(5, 5));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(95, 5));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(5, 95));

    // Inside the rotated clip, outside the parent (layout clip).
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(110, 60));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(60, 130));
}

//------------------------------------------------------------------------
//
// Two red 100x100 Paths whose Data is a GeometryGroup of the square 0..100 and the square 25..75. With FillRule
// EvenOdd the inner square is a hole (the green background shows through); with Nonzero it is filled.
// Both Paths also provide an alpha mask.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::GeometryGroupFillRuleRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    const wchar_t* c_pathTemplate =
        L"    <Path x:Name='%s' Width='100' Height='100' Fill='#FFFF0000'>"
        L"      <Path.Data>"
        L"        <GeometryGroup FillRule='%s'>"
        L"          <RectangleGeometry Rect='0,0,100,100'/>"
        L"          <RectangleGeometry Rect='25,25,50,50'/>"
        L"        </GeometryGroup>"
        L"      </Path.Data>"
        L"    </Path>";
    wchar_t evenOddPath[512] = {};
    wchar_t nonzeroPath[512] = {};
    VERIFY_IS_GREATER_THAN(swprintf_s(evenOddPath, c_pathTemplate, L"evenOdd", L"EvenOdd"), 0);
    VERIFY_IS_GREATER_THAN(swprintf_s(nonzeroPath, c_pathTemplate, L"nonzero", L"Nonzero"), 0);

    Grid^ host = nullptr;
    RunOnUIThread([&]()
    {
        host = safe_cast<Grid^>(XamlReader::Load(ref new Platform::String((std::wstring(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
            L"  <StackPanel Orientation='Horizontal' HorizontalAlignment='Left' VerticalAlignment='Top'>")
            + evenOddPath + nonzeroPath +
            L"  </StackPanel>"
            L"</Grid>").c_str())));
        TestServices::WindowHelper->WindowContent = host;
    });
    TestServices::WindowHelper->WaitForIdle();

    const CapturedPixels captured = CaptureElementPixels(host, 200.0);
    VERIFY_ARE_EQUAL(captured.pixelWidth, captured.pixelHeight);

    // EvenOdd (left): the ring is filled, the inner square is a hole.
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(10, 10));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(90, 50));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(50, 50));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(35, 65));

    // Nonzero (right): both squares have the same winding, so everything is filled.
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(110, 10));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(150, 50));
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(135, 65));

    // Below the Paths.
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(50, 150));
    VERIFY_ARE_EQUAL(c_greenPixel, captured.At(150, 150));

    RunOnUIThread([&]()
    {
        // Each Path provides an alpha mask of its fill.
        for (const wchar_t* name : { L"evenOdd", L"nonzero" })
        {
            auto path = safe_cast<Path^>(host->FindName(ref new Platform::String(name)));
            VERIFY_IS_NOT_NULL(path->GetAlphaMask());
        }
        host = nullptr;
    });
}

//------------------------------------------------------------------------
//
// 1) An 80x80 red Rectangle in a 60x60 Grid at (70,70) (so it is layout-clipped to its 60x60 slot), with its own
//    Clip 0..70, rotated by 30 degrees around the slot center (100,100). A point is red only if it is inside both
//    the rotated slot and the rotated clip; the sample points are chosen so that the expected color doesn't depend
//    on whether the layout clip is applied before or after the rotation.
// 2) A red 100x100 Border at (50,50) with a PlaneProjection (rotated by 30 degrees around the vertical axis through
//    its center) and a Clip of its left half: only the projected left half is red.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::RotatedAndProjectedClipsRTBWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 300));

    {
        LOG_OUTPUT(L"Case: rotated element with a layout clip and a clip");
        const CapturedPixels captured = LoadAndCapture200(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
            L"  <Grid Width='60' Height='60' Margin='70,70,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"    <Rectangle Width='80' Height='80' HorizontalAlignment='Left' VerticalAlignment='Top' Fill='#FFFF0000'>"
            L"      <Rectangle.RenderTransform><RotateTransform Angle='30' CenterX='30' CenterY='30'/></Rectangle.RenderTransform>"
            L"      <Rectangle.Clip><RectangleGeometry Rect='0,0,70,70'/></Rectangle.Clip>"
            L"    </Rectangle>"
            L"  </Grid>"
            L"</Grid>");

        // Inside the rotated slot (and clip) and inside the unrotated slot 70..130.
        VERIFY_ARE_EQUAL(c_redPixel, captured.At(100, 100));
        VERIFY_ARE_EQUAL(c_redPixel, captured.At(100, 80));
        VERIFY_ARE_EQUAL(c_redPixel, captured.At(80, 118));

        // In the unrotated slot, but outside the rotated slot and clip (above their rotated top edge).
        VERIFY_ARE_EQUAL(c_greenPixel, captured.At(127, 73));

        // Outside the slot, but inside the rotated clip and Rectangle: the layout clip cuts it off.
        VERIFY_ARE_EQUAL(c_greenPixel, captured.At(100, 140));

        // Outside everything.
        VERIFY_ARE_EQUAL(c_greenPixel, captured.At(150, 100));
        VERIFY_ARE_EQUAL(c_greenPixel, captured.At(20, 20));
    }

    {
        LOG_OUTPUT(L"Case: projected element with a clip");
        const CapturedPixels captured = LoadAndCapture200(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
            L"      Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FF00FF00'>"
            L"  <Border Width='100' Height='100' Margin='50,50,0,0' HorizontalAlignment='Left' VerticalAlignment='Top' Background='#FFFF0000'>"
            L"    <Border.Projection><PlaneProjection RotationY='30'/></Border.Projection>"
            L"    <Border.Clip><RectangleGeometry Rect='0,0,50,100'/></Border.Clip>"
            L"  </Border>"
            L"</Grid>");

        // The rotation shortens the element horizontally around its center (x = 100): the left half covers about
        // 57..100 and the clipped-away right half would cover about 100..143.
        VERIFY_ARE_EQUAL(c_redPixel, captured.At(70, 100));
        VERIFY_ARE_EQUAL(c_redPixel, captured.At(90, 80));
        VERIFY_ARE_EQUAL(c_greenPixel, captured.At(115, 100));
        VERIFY_ARE_EQUAL(c_greenPixel, captured.At(130, 120));
        VERIFY_ARE_EQUAL(c_greenPixel, captured.At(20, 20));
    }
}

void RenderTargetBitmapTests::ScrollViewerContentOnPixelGridWUCFull()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);
    ScrollViewerContentOnPixelGridInternal(1.25f);
    ScrollViewerContentOnPixelGridInternal(1.0f);
}

//------------------------------------------------------------------------
//
// Captures the same text at the same offset once as ScrollViewer content
// (a manipulatable comp node, which is pixel snapped) and once inside a
// Border, and verifies the two bitmaps match. 12.8 x 5.6 DIPs is a whole
// number of pixels at scale 1.25 but not a whole number of DIPs, so snapping
// to DIPs inside the capture would shift the ScrollViewer text by
// 0.25 x 0.5 pixels.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::ScrollViewerContentOnPixelGridInternal(float scale)
{
    LOG_OUTPUT(L"Scale %f", scale);
    TestServices::WindowHelper->SetWindowSizeOverrideWithWindowScale(wf::Size(400, 300), scale);

    Border^ scrollViewerHost = nullptr;
    Border^ borderHost = nullptr;

    RunOnUIThread([&]()
    {
        const Thickness contentOffset({12.8, 5.6, 0, 0});

        auto makeText = []()
        {
            auto text = ref new TextBlock();
            text->Text = L"QWEASDZXCabcdefg";
            text->Foreground = ref new SolidColorBrush(Colors::White);
            return text;
        };

        auto makeHost = [](UIElement^ child)
        {
            auto host = ref new Border();
            host->Width = 200;
            host->Height = 100;
            host->Background = ref new SolidColorBrush(Colors::Black);
            host->Child = child;
            return host;
        };

        auto scrollViewer = ref new ScrollViewer();
        scrollViewer->Margin = contentOffset;
        scrollViewer->VerticalScrollBarVisibility = ScrollBarVisibility::Hidden;
        auto scrollingText = makeText();
        scrollingText->Height = 400;
        scrollViewer->Content = scrollingText;
        scrollViewerHost = makeHost(scrollViewer);

        auto border = ref new Border();
        border->Margin = contentOffset;
        border->Child = makeText();
        borderHost = makeHost(border);

        auto root = ref new StackPanel();
        root->Children->Append(scrollViewerHost);
        root->Children->Append(borderHost);
        TestServices::WindowHelper->WindowContent = root;
    });

    TestServices::WindowHelper->WaitForIdle();

    auto capture = [](UIElement^ element, int& width, int& height)
    {
        auto renderedEvent = std::make_shared<Event>();
        auto getPixelsEvent = std::make_shared<Event>();
        RenderTargetBitmap^ rtb = nullptr;
        wf::IAsyncOperation<IBuffer^>^ getPixelsAsyncOperation = nullptr;
        IBuffer^ buffer = nullptr;

        RunOnUIThread([&]()
        {
            rtb = ref new RenderTargetBitmap();
            create_task(rtb->RenderAsync(element)).then([renderedEvent]()
            {
                renderedEvent->Set();
            });
        });
        renderedEvent->WaitForDefault();

        RunOnUIThread([&]()
        {
            width = rtb->PixelWidth;
            height = rtb->PixelHeight;
            getPixelsAsyncOperation = rtb->GetPixelsAsync();
            getPixelsAsyncOperation->Completed = ref new wf::AsyncOperationCompletedHandler<IBuffer^>(
                [&buffer, getPixelsEvent](wf::IAsyncOperation<IBuffer^>^ operation, wf::AsyncStatus)
            {
                buffer = operation->GetResults();
                getPixelsEvent->Set();
            });
        });
        getPixelsEvent->WaitForDefault();

        Platform::Array<byte>^ pixels = nullptr;
        RunOnUIThread([&]()
        {
            pixels = ref new Platform::Array<byte>(buffer->Length);
            DataReader::FromBuffer(buffer)->ReadBytes(pixels);
        });
        return pixels;
    };

    int scrollViewerWidth = 0, scrollViewerHeight = 0, borderWidth = 0, borderHeight = 0;
    auto scrollViewerPixels = capture(scrollViewerHost, scrollViewerWidth, scrollViewerHeight);
    auto borderPixels = capture(borderHost, borderWidth, borderHeight);

    VERIFY_ARE_EQUAL(static_cast<int>(200 * scale + 0.5f), scrollViewerWidth);
    VERIFY_ARE_EQUAL(static_cast<int>(100 * scale + 0.5f), scrollViewerHeight);
    VERIFY_ARE_EQUAL(scrollViewerWidth, borderWidth);
    VERIFY_ARE_EQUAL(scrollViewerHeight, borderHeight);
    VERIFY_ARE_EQUAL(scrollViewerPixels->Length, borderPixels->Length);

    // The text must be in the bitmap, and land on the same pixels in both.
    unsigned int textPixels = 0;
    unsigned int mismatchedPixels = 0;
    for (unsigned int i = 0; i < borderPixels->Length; i += 4)
    {
        if (borderPixels[i + 1] > 128)
        {
            ++textPixels;
        }

        for (unsigned int channel = 0; channel < 3; ++channel)
        {
            if (std::abs(static_cast<int>(scrollViewerPixels[i + channel]) - static_cast<int>(borderPixels[i + channel])) > 8)
            {
                ++mismatchedPixels;
                break;
            }
        }
    }

    LOG_OUTPUT(L"Text pixels: %u, mismatched pixels: %u", textPixels, mismatchedPixels);
    VERIFY_IS_GREATER_THAN(textPixels, 0u);
    VERIFY_ARE_EQUAL(0u, mismatchedPixels);
}

//------------------------------------------------------------------------
//
// A red 100x50 Border whose blue child rectangle overflows it to x = 150. Rendered on its own, the bitmap covers the
// overflow (150x50). Under a parent with a 3D rotation (Transform3D with depth) the bitmap has the Border's layout
// size, 100x50.
//
//------------------------------------------------------------------------
void RenderTargetBitmapTests::RenderElementInTransform3DSubtreeUsesLayoutSize()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    Grid^ depthParent = nullptr;
    Border^ target = nullptr;
    auto releaseElements = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                target = nullptr;
                depthParent = nullptr;
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Releasing the test objects on the UI thread failed.");
        }
    });

    RunOnUIThread([&]()
    {
        auto overflow = ref new xaml_shapes::Rectangle();
        overflow->Width = 50;
        overflow->Height = 20;
        overflow->Fill = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);
        Canvas::SetLeft(overflow, 100);
        auto canvas = ref new Canvas();
        canvas->Children->Append(overflow);

        target = ref new Border();
        target->Width = 100;
        target->Height = 50;
        target->HorizontalAlignment = HorizontalAlignment::Left;
        target->VerticalAlignment = VerticalAlignment::Top;
        target->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
        target->Child = canvas;

        depthParent = ref new Grid();
        depthParent->Width = 300;
        depthParent->Height = 200;
        depthParent->Children->Append(target);
        TestServices::WindowHelper->WindowContent = depthParent;
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"> Without 3D, the bitmap includes the overflowing child.");
    const uint32_t bluePixel = 0xFF0000FF;
    CapturedPixels captured = CaptureElementPixels(target, 150.0);
    VERIFY_ARE_EQUAL(150, captured.pixelWidth);
    VERIFY_ARE_EQUAL(50, captured.pixelHeight);
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(50, 40));
    VERIFY_ARE_EQUAL(bluePixel, captured.At(125, 10));

    LOG_OUTPUT(L"> In a subtree with 3D depth, the bitmap has the layout size.");
    RunOnUIThread([&]()
    {
        auto rotation = ref new Media3D::CompositeTransform3D();
        rotation->RotationY = 20;
        depthParent->Transform3D = rotation;
    });
    TestServices::WindowHelper->WaitForIdle();
    captured = CaptureElementPixels(target, 100.0);
    VERIFY_ARE_EQUAL(100, captured.pixelWidth);
    VERIFY_ARE_EQUAL(50, captured.pixelHeight);
    VERIFY_ARE_EQUAL(c_redPixel, captured.At(50, 40));
}

} } } } } }
