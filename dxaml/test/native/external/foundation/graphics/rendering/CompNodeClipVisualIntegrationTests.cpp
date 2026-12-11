// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CompNodeClipVisualIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <RenderingProbeTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::RenderingProbe;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    const uint32_t c_blue = 0xFF0000FF;
    const uint32_t c_green = 0xFF00FF00;
    const uint32_t c_white = 0xFFFFFFFF;
}

bool CompNodeClipVisualIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool CompNodeClipVisualIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool CompNodeClipVisualIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void CompNodeClipVisualIntegrationTests::FlowDirectionChangeOnTranslatedRoundedGridKeepsCornerClip()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    // A white 200x100 Canvas (its background makes the capture start at its origin). Grid at (20, 20), 60x40,
    // translated by 2 to the right: it covers x 22..82, y 20..60. A blue child fills it and a green 20x10 child is
    // aligned to the start, vertically centered (y 35..45).
    xaml_controls::Canvas^ root = nullptr;
    xaml_controls::Grid^ grid = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { root = nullptr; grid = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        root = ref new xaml_controls::Canvas();
        root->Width = 200;
        root->Height = 100;
        root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
        grid = ref new xaml_controls::Grid();
        grid->Width = 60;
        grid->Height = 40;
        grid->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(16);
        grid->FlowDirection = xaml::FlowDirection::RightToLeft;
        grid->Translation = { 2, 0, 0 };
        // CenterPoint is a strict-only facade: setting it puts the Grid in strict mode, where its RightToLeft mirroring and
        // rounded corners are applied through the comp node's own clip visuals (the mirroring one sits above the corner clip).
        grid->CenterPoint = { 30, 20, 0 };
        auto fill = ref new xaml_shapes::Rectangle();
        fill->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
        auto marker = ref new xaml_shapes::Rectangle();
        marker->Width = 20;
        marker->Height = 10;
        marker->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        marker->VerticalAlignment = xaml::VerticalAlignment::Center;
        marker->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Lime);
        grid->Children->Append(fill);
        grid->Children->Append(marker);
        xaml_controls::Canvas::SetLeft(grid, 20);
        xaml_controls::Canvas::SetTop(grid, 20);
        root->Children->Append(grid);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"RightToLeft: the start-aligned child is on the right.");
    auto captured = CaptureElementWhen(root, 200, 72, 40, [](uint32_t pixel) { return IsNearColor(pixel, c_green); });
    captured->VerifyColor(72, 40, c_green);
    captured->VerifyColor(32, 40, c_blue);
    captured->VerifyColor(52, 28, c_blue);
    captured->VerifyColor(24, 22, c_white);
    captured->VerifyColor(80, 58, c_white);

    LOG_OUTPUT(L"LeftToRight: the child moves to the left and the rounded corners still clip the children.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { grid->FlowDirection = xaml::FlowDirection::LeftToRight; }));
    TestServices::WindowHelper->WaitForIdle();
    captured = CaptureElementWhen(root, 200, 32, 40, [](uint32_t pixel) { return IsNearColor(pixel, c_green); });
    captured->VerifyColor(32, 40, c_green);
    captured->VerifyColor(72, 40, c_blue);
    captured->VerifyColor(52, 28, c_blue);
    captured->VerifyColor(24, 22, c_white);
    captured->VerifyColor(80, 22, c_white);
    captured->VerifyColor(24, 58, c_white);
    captured->VerifyColor(80, 58, c_white);
}

void CompNodeClipVisualIntegrationTests::ThemeAnimationOfStrictElementRendersLikeUnanimatedTwin()
{
    namespace xaml_anim = Microsoft::UI::Xaml::Media::Animation;
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    // Two identical 40x30 blue Rectangles, rotated by 90 degrees about their centers through strict-only facades: each
    // covers a 30x40 footprint (x 25..55 and 105..135, y 15..55). The storyboard pops in only the first one.
    xaml_controls::Canvas^ root = nullptr;
    xaml_anim::Storyboard^ popIn = nullptr;
    wf::EventRegistrationToken completedToken{};
    auto completed = std::make_shared<Event>();
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            if (popIn != nullptr)
            {
                if (completedToken.Value != 0)
                {
                    popIn->Completed -= completedToken;
                }
                popIn->Stop();
            }
            popIn = nullptr;
            root = nullptr;
        });
    });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        root = safe_cast<xaml_controls::Canvas^>(xaml_markup::XamlReader::Load(
            L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
            L"        Width='200' Height='100' Background='White'>"
            L"  <Canvas.Resources>"
            L"    <Storyboard x:Key='popIn'><PopInThemeAnimation TargetName='animated' FromHorizontalOffset='40' FromVerticalOffset='10'/></Storyboard>"
            L"  </Canvas.Resources>"
            L"  <Rectangle x:Name='animated' Canvas.Left='20' Canvas.Top='20' Width='40' Height='30' Fill='Blue'/>"
            L"  <Rectangle x:Name='twin' Canvas.Left='100' Canvas.Top='20' Width='40' Height='30' Fill='Blue'/>"
            L"</Canvas>"));
        for (auto name : { L"animated", L"twin" })
        {
            auto rectangle = safe_cast<xaml_shapes::Rectangle^>(root->FindName(ref new Platform::String(name)));
            rectangle->CenterPoint = { 20, 15, 0 };
            rectangle->Rotation = 90;
        }
        popIn = safe_cast<xaml_anim::Storyboard^>(root->Resources->Lookup(L"popIn"));
        completedToken = popIn->Completed += ref new wf::EventHandler<Platform::Object^>([completed](Platform::Object^, Platform::Object^) { completed->Set(); });
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { popIn->Begin(); }));
    VERIFY_IS_TRUE(completed->WaitForNoThrow(std::chrono::milliseconds(10000)), L"The theme animation completes.");
    TestServices::WindowHelper->WaitForIdle();

    // Both footprints are rotated and filled, and the area of the unrotated rectangles outside them stays white.
    auto captured = CaptureElementWhen(root, 200, 40, 52, [](uint32_t pixel) { return IsNearColor(pixel, c_blue); });
    for (double dx : { 0.0, 80.0 })
    {
        captured->VerifyColor(40 + dx, 35, c_blue);
        captured->VerifyColor(40 + dx, 17, c_blue);
        captured->VerifyColor(40 + dx, 52, c_blue);
        captured->VerifyColor(22 + dx, 35, c_white);
        captured->VerifyColor(58 + dx, 35, c_white);
        captured->VerifyColor(40 + dx, 58, c_white);
    }
    // The animated rectangle renders exactly like its twin.
    int differences = 0;
    for (int y = 10; y < 60; ++y)
    {
        for (int x = 15; x < 65; ++x)
        {
            const uint32_t animated = captured->At(x, y);
            const uint32_t twin = captured->At(x + 80, y);
            if (animated != twin && differences++ < 10)
            {
                LOG_OUTPUT(L"Pixel (%d, %d) = %08x differs from the twin's %08x", x, y, animated, twin);
            }
        }
    }
    VERIFY_ARE_EQUAL(0, differences);
}

void CompNodeClipVisualIntegrationTests::ScrollViewerScrollsStrictContentAfterItsViewportCollapsedAndReturned()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    xaml_controls::Canvas^ root = nullptr;
    xaml_controls::ScrollViewer^ viewer = nullptr;
    xaml_shapes::Rectangle^ content = nullptr;
    auto release = wil::scope_exit([&]() { ReleaseOnUIThread([&]() { content = nullptr; viewer = nullptr; root = nullptr; }); });
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        root = ref new xaml_controls::Canvas();
        viewer = ref new xaml_controls::ScrollViewer();
        viewer->Width = 200;
        viewer->Height = 200;
        viewer->CanContentRenderOutsideBounds = true;
        viewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        viewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Hidden;
        content = ref new xaml_shapes::Rectangle();
        content->Width = 200;
        content->Height = 600;
        content->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
        // A strict-only facade keeps the content's own comp node while it is not manipulatable.
        content->CenterPoint = { 100, 300, 0 };
        content->Rotation = 0.01f;
        viewer->Content = content;
        root->Children->Append(viewer);
        TestServices::WindowHelper->WindowContent = root;
    }));
    TestServices::WindowHelper->WaitForIdle();

    auto scrollTo = [&](double offset)
    {
        bool accepted = false;
        VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
        {
            accepted = viewer->ChangeView(nullptr, ref new Platform::Box<double>(offset), nullptr, true);
        }));
        VERIFY_IS_TRUE(accepted);
        double actual = -1;
        const ULONGLONG start = GetTickCount64();
        do
        {
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { actual = viewer->VerticalOffset; }));
        } while (actual != offset && GetTickCount64() - start < 5000);
        LOG_OUTPUT(L"ChangeView to %.0f: VerticalOffset %.1f", offset, actual);
        VERIFY_ARE_EQUAL(offset, actual);
    };

    LOG_OUTPUT(L"The content scrolls in its viewport.");
    scrollTo(50);

    LOG_OUTPUT(L"Collapse the viewport, then change the content while it is not manipulatable.");
    double viewportHeight = -1;
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { viewer->Height = 0; }));
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]()
    {
        viewportHeight = viewer->ViewportHeight;
        content->Fill = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Lime);
    }));
    TestServices::WindowHelper->WaitForIdle();
    LOG_OUTPUT(L"Collapsed viewport height %.1f", viewportHeight);
    VERIFY_ARE_EQUAL(0.0, viewportHeight);

    LOG_OUTPUT(L"Restore the viewport: the content scrolls again and shows the fill set while the viewport was collapsed.");
    VERIFY_ARE_EQUAL(S_OK, RunOnUIThreadAndGetHResult([&]() { viewer->Height = 200; }));
    TestServices::WindowHelper->WaitForIdle();
    scrollTo(100);
    auto captured = CaptureElementWhen(viewer, 200, 100, 100, [](uint32_t pixel) { return IsNearColor(pixel, c_green); });
    captured->VerifyColor(100, 100, c_green);
    captured->VerifyColor(10, 10, c_green);
    captured->VerifyColor(190, 190, c_green);
}

} } } } } }
