// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PlaneProjectionTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <FileLoader.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <WUCRenderingScopeGuard.h>

using namespace ::Windows::UI;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Animation;
using namespace Microsoft::UI::Xaml::Media::Media3D;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;
using namespace MockDComp;
using namespace ::Windows::Storage::Streams;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

bool PlaneProjectionTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool PlaneProjectionTests::TestSetup()
{
    test_infra::TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool PlaneProjectionTests::TestCleanup()
{
    test_infra::TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void PlaneProjectionTests::AnimateToIdentity()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    const auto& wh = TestServices::WindowHelper;
    const auto& u = TestServices::Utilities;

    PlaneProjection^ projection;
    Storyboard^ storyboard;

    ::Windows::Foundation::TimeSpan timeSpan100s;
    timeSpan100s.Duration = 1000000000L;

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> Creating tree with a PlaneProjection.");

        projection = ref new PlaneProjection();
        projection->RotationY = 30;

        Canvas^ canvas = ref new Canvas();
        canvas->Width = 50;
        canvas->Height = 50;
        canvas->Background = ref new SolidColorBrush(Colors::Red);
        canvas->Projection = projection;

        Canvas^ root = ref new Canvas();
        root->Children->Append(canvas);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> Animate PlaneProjection to identity.");

        DoubleAnimation^ da = ref new DoubleAnimation();
        da->From = 30.0;
        da->To = 360.0;
        da->Duration = DurationHelper::FromTimeSpan(timeSpan100s);
        Storyboard::SetTarget(da, projection);
        Storyboard::SetTargetProperty(da, L"RotationY");

        storyboard = ref new Storyboard();
        storyboard->Children->Append(da);

        LOG_OUTPUT(L"> Starting the Storyboard marks the PlaneProjection's cached 4x4 matrix as dirty.");
        storyboard->Begin();

        LOG_OUTPUT(L"> Accessing the ProjectionMatrix property consumes the dirty flag.");
        auto matrix = projection->ProjectionMatrix;
    });
    wh->SynchronouslyTickUIThread(2);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> The Storyboard going into Filling should mark the PlaneProjection's cached 4x4 matrix as dirty again.");
        storyboard->Seek(timeSpan100s);
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"identity");
}

//------------------------------------------------------------------------
//
// A projected Canvas holds a red 20x20 Rectangle at (0,0) and a blue one at (20,0), inside a white 100x100 host.
// Without its own size, the Canvas rotates around the center of its content (20,10), so the two squares swap places;
// the same holds for such a Canvas that is the top header of a ScrollViewer. With Width and Height 100 the Canvas
// rotates around (50,50), so the squares end up mirrored in the bottom-right corner.
//
//------------------------------------------------------------------------
void PlaneProjectionTests::UnsizedCanvasProjectionCentersOnContentBounds()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(300, 300), 1.0f);

    const uint32_t white = 0xFFFFFFFF;
    const uint32_t red = 0xFFFF0000;
    const uint32_t blue = 0xFF0000FF;

    Canvas^ host = nullptr;
    Canvas^ projected = nullptr;
    Canvas^ headerHost = nullptr;
    auto releaseElements = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            headerHost = nullptr;
            projected = nullptr;
            host = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        auto makeProjectedCanvas = []()
        {
            auto canvas = ref new Canvas();
            for (int i = 0; i < 2; ++i)
            {
                auto square = ref new Microsoft::UI::Xaml::Shapes::Rectangle();
                square->Width = 20;
                square->Height = 20;
                square->Fill = ref new SolidColorBrush(i == 0 ? Microsoft::UI::Colors::Red : Microsoft::UI::Colors::Blue);
                Canvas::SetLeft(square, 20.0 * i);
                canvas->Children->Append(square);
            }
            auto projection = ref new PlaneProjection();
            projection->RotationZ = 180;
            canvas->Projection = projection;
            return canvas;
        };
        auto makeHost = [](UIElement^ child)
        {
            auto canvas = ref new Canvas();
            canvas->Width = 100;
            canvas->Height = 100;
            canvas->Background = ref new SolidColorBrush(Microsoft::UI::Colors::White);
            canvas->Children->Append(child);
            return canvas;
        };

        projected = makeProjectedCanvas();
        host = makeHost(projected);
        auto scrollViewer = ref new ScrollViewer();
        scrollViewer->Width = 100;
        scrollViewer->Height = 100;
        scrollViewer->TopHeader = makeProjectedCanvas();
        headerHost = makeHost(scrollViewer);

        auto root = ref new StackPanel();
        root->Orientation = Orientation::Horizontal;
        root->Children->Append(host);
        root->Children->Append(headerHost);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    auto capture = [&](Canvas^ target)
    {
        auto captured = CaptureElementWhen(target, 100.0, 10, 10, IsOpaque);
        // The projected content's bounds round up by one pixel; the window scale is 1, so logical == physical pixels.
        VERIFY_IS_TRUE(captured->width >= 100 && captured->width <= 101);
        VERIFY_IS_TRUE(captured->height >= 100 && captured->height <= 101);
        captured->scale = 1.0;
        return captured;
    };
    auto verifySwapped = [&](const std::shared_ptr<CapturedPixels>& captured)
    {
        captured->VerifyColor(10, 10, blue);
        captured->VerifyColor(30, 10, red);
        captured->VerifyColor(10, 30, white);
        captured->VerifyColor(90, 90, white);
    };

    LOG_OUTPUT(L"> Unsized Canvas: rotated around the center of its content.");
    double projectedWidth = -1, projectedHeight = -1;
    RunOnUIThread([&]()
    {
        projectedWidth = projected->ActualWidth;
        projectedHeight = projected->ActualHeight;
    });
    VERIFY_ARE_EQUAL(0.0, projectedWidth);
    VERIFY_ARE_EQUAL(0.0, projectedHeight);
    verifySwapped(capture(host));

    LOG_OUTPUT(L"> Unsized Canvas as the top header of a ScrollViewer: rotated around the center of its content.");
    verifySwapped(capture(headerHost));

    LOG_OUTPUT(L"> Canvas with Width and Height 100: rotated around (50,50).");
    RunOnUIThread([&]()
    {
        projected->Width = 100;
        projected->Height = 100;
    });
    wh->WaitForIdle();
    auto captured = capture(host);
    captured->VerifyColor(10, 10, white);
    captured->VerifyColor(30, 10, white);
    captured->VerifyColor(70, 90, blue);
    captured->VerifyColor(90, 90, red);
}

} } } } } }
