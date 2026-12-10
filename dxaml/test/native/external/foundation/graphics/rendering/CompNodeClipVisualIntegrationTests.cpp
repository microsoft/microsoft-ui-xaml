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

} } } } } }
