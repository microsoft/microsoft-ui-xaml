// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "BorderTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include "FileLoader.h"
#include "TestCleanupWrapper.h"
#include <WUCRenderingScopeGuard.h>
#include <SafeEventRegistration.h>
#include <HostingCoverageXamlTestHooks.h>
#include <SurfaceIdModeScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <fstream>
#include <set>

using namespace ::Windows::UI;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;

using namespace test_infra;
using namespace MockDComp;
using namespace ::Windows::Storage::Streams;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

Platform::String^ BorderTests::GetResourcesPath() const
{
    return GetPackageFolder() + L"resources\\native\\foundation\\graphics\\rendering\\";
}

bool BorderTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool BorderTests::TestSetup()
{
    test_infra::TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool BorderTests::TestCleanup()
{
    test_infra::TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void BorderTests::RenderSolidColorBorders()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    Canvas^ rootCanvas = safe_cast<Canvas^>(LoadXamlFileOnUIThread(GetResourcesPath() + L"SolidColorBorders.xaml"));
    RunOnUIThread([&]()
    {
        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::AllSurfaces);
}

void BorderTests::BorderDiscardMaskOnResizeWUC()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    BorderDiscardMaskOnResizeInternal();
}

void BorderTests::BorderDiscardMaskOnResizeInternal()
{
    LOG_OUTPUT(L"[Border renders with alpha mask.]");
    Canvas^ rootCanvas;
    Border^ elem;
    RunOnUIThread([&]()
    {
        elem = ref new Border();
        elem->Width = 30;
        elem->Height = 30;
        elem->BorderThickness = xaml::Thickness({ 2,2,2,2 });
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));

        rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(elem);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, "1");

    LOG_OUTPUT(L"[Border gets an opaque brush. No longer renders with alpha mask.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[Border gets a new size. The old alpha mask is now incorrect.]");
    RunOnUIThread([&]()
    {
        elem->Width = 60;
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[Border gets a transparent brush, and renders with an alpha mask once again. The alpha mask should be updated with the new size.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));
    });
    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"2");
}

void BorderTests::GridDiscardMaskOnResizeWUC()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    GridDiscardMaskOnResizeInternal();
}

void BorderTests::GridDiscardMaskOnResizeInternal()
{
    LOG_OUTPUT(L"[Border renders with alpha mask.]");
    Canvas^ rootCanvas;
    Grid^ elem;
    RunOnUIThread([&]()
    {
        elem = ref new Grid();
        elem->Width = 30;
        elem->Height = 30;
        elem->BorderThickness = xaml::Thickness({ 2,2,2,2 });
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));

        rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(elem);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, "1");

    LOG_OUTPUT(L"[Grid gets an opaque brush. No longer renders with alpha mask.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[Grid gets a new size. The old alpha mask is now incorrect.]");
    RunOnUIThread([&]()
    {
        elem->Width = 60;
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[Grid gets a transparent brush, and renders with an alpha mask once again. The alpha mask should be updated with the new size.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));
    });
    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"2");
}

void BorderTests::ContentPresenterDiscardMaskOnResizeWUC()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    ContentPresenterDiscardMaskOnResizeInternal();
}

void BorderTests::ContentPresenterDiscardMaskOnResizeInternal()
{
    LOG_OUTPUT(L"[ContentPresenter renders with alpha mask.]");
    Canvas^ rootCanvas;
    ContentPresenter^ elem;
    RunOnUIThread([&]()
    {
        elem = ref new ContentPresenter();
        elem->Width = 30;
        elem->Height = 30;
        elem->BorderThickness = xaml::Thickness({ 2,2,2,2 });
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));

        rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(elem);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, "1");

    LOG_OUTPUT(L"[ContentPresenter gets an opaque brush. No longer renders with alpha mask.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[ContentPresenter gets a new size. The old alpha mask is now incorrect.]");
    RunOnUIThread([&]()
    {
        elem->Width = 60;
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[ContentPresenter gets a transparent brush, and renders with an alpha mask once again. The alpha mask should be updated with the new size.]");
    RunOnUIThread([&]()
    {
        elem->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(0x80, 0xff, 0, 0));
    });
    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"2");
}

void BorderTests::RectangleDiscardMaskOnResizeWUC()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    RectangleDiscardMaskOnResizeInternal();
}

void BorderTests::RectangleDiscardMaskOnResizeInternal()
{
    LOG_OUTPUT(L"[Rectangle renders with alpha mask.]");
    Canvas^ rootCanvas;
    Microsoft::UI::Xaml::Shapes::Rectangle^ elem;
    RunOnUIThread([&]()
    {
        elem = ref new Microsoft::UI::Xaml::Shapes::Rectangle();
        elem->Width = 30;
        elem->Height = 30;
        elem->StrokeThickness = 2;
        elem->Stroke = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));

        rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(elem);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, "1");

    LOG_OUTPUT(L"[Rect loses its stroke. No longer renders with alpha mask.]");
    RunOnUIThread([&]()
    {
        elem->Stroke = nullptr;
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[Rect gets a new size. The old alpha mask is now incorrect.]");
    RunOnUIThread([&]()
    {
        elem->Width = 60;
    });
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"[Rect gets a stroke, and renders with an alpha mask once again. The alpha mask should be updated with the new size.]");
    RunOnUIThread([&]()
    {
        elem->Stroke = ref new SolidColorBrush(ColorHelper::FromArgb(0xff, 0xff, 0, 0));
    });
    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"2");
}

void BorderTests::RenderTransparentBordersAndBackgrounds()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(600, 600));
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);

    xaml_media::SolidColorBrush^ transparentBrush = nullptr;
    xaml_controls::Border^ border = nullptr;

    LOG_OUTPUT(L"A null Background and a null BorderBrush should result in zero Visuals.");
    RunOnUIThread([&]()
    {
        transparentBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(0, 0, 0, 0));
        border = ref new xaml_controls::Border();

        border->Width = 200;
        border->Height = 200;

        border->Background = nullptr;
        border->BorderBrush = nullptr;
        border->BorderThickness = xaml::Thickness({ 0,0,0,0 });

        TestServices::WindowHelper->WindowContent = border;
    });
    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "ZeroVisuals");

    LOG_OUTPUT(L"A transparent Background and a null BorderBrush should result in one Visual deflated based on the BorderThickness.");
    RunOnUIThread([&]()
    {
        border->Background = transparentBrush;
        border->BorderBrush = nullptr;
        border->BorderThickness = xaml::Thickness({ 2,2,2,2 });
    });
    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "DeflatedSingleVisual");

    LOG_OUTPUT(L"A null Background and a transparent BorderBrush with an all-zeroes BorderThickness should result in zero Visuals.");
    RunOnUIThread([&]()
    {
        border->Background = nullptr;
        border->BorderBrush = transparentBrush;
        border->BorderThickness = xaml::Thickness({ 0,0,0,0 });
    });
    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "ZeroVisuals");

    LOG_OUTPUT(L"A null Background and a transparent BorderBrush with a non-zero BorderThickness should result in one NineGrid.");
    RunOnUIThread([&]()
    {
        border->Background = nullptr;
        border->BorderBrush = transparentBrush;
        border->BorderThickness = xaml::Thickness({ 2,2,2,2 });
    });
    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "SingleNineGrid");

    LOG_OUTPUT(L"A transparent Background and a transparent BorderBrush should result in one Visual inflated.");
    RunOnUIThread([&]()
    {
        border->Background = transparentBrush;
        border->BorderBrush = transparentBrush;
        border->BorderThickness = xaml::Thickness({ 0,0,0,0 }); /* All-zeroes thickness*/
    });
    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "InflatedSingleVisual");

    LOG_OUTPUT(L"A transparent Background and a transparent BorderBrush should result in one Visual inflated.");
    RunOnUIThread([&]()
    {
        border->Background = transparentBrush;
        border->BorderBrush = transparentBrush;
        border->BorderThickness = xaml::Thickness({ 2,2,2,2 }); /* Non-zero thickness */
    });
    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, "InflatedSingleVisual");
}

void BorderTests::NineGridWithRoundedCorners()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    LOG_OUTPUT(L"[Border renders with alpha mask and a hollow NineGrid.]");
    RunOnUIThread([&]()
    {
        xaml_controls::Border^ border = ref new xaml_controls::Border();
        border->Width = 100;
        border->Height = 100;
        border->BorderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 20,20,20,20 });
        border->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(30);

        Canvas^ rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(border);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

void BorderTests::RoundedCornersLayoutRounding()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestServices::WindowHelper->SetWindowSizeOverrideWithWindowScale(wf::Size(400, 300), 1.5f);

    LOG_OUTPUT(L"[1px thick border under 1.5x scale should be rounded up.]");
    RunOnUIThread([&]()
    {
        xaml_controls::Border^ square = ref new xaml_controls::Border();
        square->Width = 50;
        square->Height = 50;
        square->BorderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        square->BorderThickness = xaml::Thickness({ 1,1,1,1 });

        xaml_controls::Border^ rounded = ref new xaml_controls::Border();
        rounded->Width = 50;
        rounded->Height = 50;
        rounded->BorderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        rounded->BorderThickness = xaml::Thickness({ 1,1,1,1 });
        rounded->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(2);
        Canvas::SetTop(rounded, 60);

        Canvas^ rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(square);
        rootCanvas->Children->Append(rounded);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

void BorderTests::RoundedCornersLayoutRounding2()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestServices::WindowHelper->SetWindowSizeOverrideWithWindowScale(wf::Size(400, 300), 1.25f);

    LOG_OUTPUT(L"[Square corners on the right edge under 1.25x scale should not cause AA pixels in the mask.]");
    RunOnUIThread([&]()
    {
        xaml_controls::Border^ rounded = ref new xaml_controls::Border();
        rounded->Width = 200;
        rounded->Height = 50;
        rounded->Background = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        rounded->CornerRadius = xaml::CornerRadiusHelper::FromRadii(10, 0, 0, 10);  // TL, TR, BR, BL

        Canvas^ rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(rounded);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

void BorderTests::RoundedCornersLayoutRounding3()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    TestServices::WindowHelper->SetWindowSizeOverrideWithWindowScale(wf::Size(400, 300), 1.25f);

    LOG_OUTPUT(L"[Square corners on the right edge under 1.25x scale with layout rounding turned off and fractional sizes should not cause AA pixels in the mask.]");
    RunOnUIThread([&]()
    {
        Canvas^ rootCanvas = ref new Canvas();
        rootCanvas->UseLayoutRounding = false;

        Border^ fractionOffset = MakeBorder(rootCanvas, 100.0f, 60.0f, 0.3f, 0.3f);
        fractionOffset->UseLayoutRounding = false;
        fractionOffset->Background = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        fractionOffset->CornerRadius = xaml::CornerRadiusHelper::FromRadii(10, 0, 0, 10);  // TL, TR, BR, BL

        Border^ fractionSize = MakeBorder(rootCanvas, 100.3f, 60.3f, 0.0f, 80.0f);
        fractionSize->UseLayoutRounding = false;
        fractionSize->Background = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        fractionSize->CornerRadius = xaml::CornerRadiusHelper::FromRadii(10, 0, 0, 10);  // TL, TR, BR, BL

        Border^ fractionCorner = MakeBorder(rootCanvas, 100.0f, 60.0f, 0.0f, 160.0f);
        fractionCorner->UseLayoutRounding = false;
        fractionCorner->Background = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        fractionCorner->CornerRadius = xaml::CornerRadiusHelper::FromRadii(10.3, 0, 0, 10.3);  // TL, TR, BR, BL

        Border^ fractionEverything = MakeBorder(rootCanvas, 100.3f, 60.3f, 0.3f, 240.3f);
        fractionEverything->UseLayoutRounding = false;
        fractionEverything->Background = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        fractionEverything->CornerRadius = xaml::CornerRadiusHelper::FromRadii(10.3, 0, 0, 10.3);  // TL, TR, BR, BL

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

void BorderTests::RoundedCornersWithNoChildren()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    xaml_controls::Border^ border;
    xaml_controls::Border^ border2;
    xaml_shapes::Rectangle^ rectangle;

    LOG_OUTPUT(L"[Borders with rounded inside corners (which require a clip). One has a child and one does not.]");
    RunOnUIThread([&]()
    {
        border = ref new xaml_controls::Border();
        border->Width = 100;
        border->Height = 100;
        border->BorderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 2,2,2,2 });
        border->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(30);

        rectangle = ref new xaml_shapes::Rectangle();
        rectangle->Width = 100;
        rectangle->Height = 100;
        rectangle->Fill = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));

        border2 = ref new xaml_controls::Border();
        border2->Width = 100;
        border2->Height = 100;
        border2->BorderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        border2->BorderThickness = xaml::Thickness({ 2,2,2,2 });
        border2->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(30);
        border2->Child = rectangle;
        Canvas::SetTop(border2, 100);

        Canvas^ rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(border);
        rootCanvas->Children->Append(border2);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"1");

    LOG_OUTPUT(L"[Moving the child to a different border]");
    RunOnUIThread([&]()
    {
        border2->Child = nullptr;
        border->Child = rectangle;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"2");

    LOG_OUTPUT(L"[Removing rounded corners]");
    RunOnUIThread([&]()
    {
        border->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(0);
        border2->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(0);
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"3");

    LOG_OUTPUT(L"[Moving the child back]");
    RunOnUIThread([&]()
    {
        border->Child = nullptr;
        border2->Child = rectangle;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"4");
}

void BorderTests::RoundedCornersZeroBorderThickness()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    xaml_controls::Border^ border;
    xaml_controls::Border^ borderWithChild;
    xaml_controls::Border^ borderWithBackground;
    xaml_controls::Grid^ grid;
    xaml_controls::ContentPresenter^ contentPresenter;

    auto setBorderThickness = [&](double value)
    {
        const xaml::Thickness thickness = xaml::ThicknessHelper::FromUniformLength(value);
        border->BorderThickness = thickness;
        borderWithChild->BorderThickness = thickness;
        borderWithBackground->BorderThickness = thickness;
        grid->BorderThickness = thickness;
        contentPresenter->BorderThickness = thickness;
    };

    LOG_OUTPUT(L"[A BorderBrush and rounded corners with a zero BorderThickness: the outline draws nothing and gets no visual. "
        L"Backgrounds and children still render.]");
    RunOnUIThread([&]()
    {
        auto makeChild = []()
        {
            auto rectangle = ref new xaml_shapes::Rectangle();
            rectangle->Width = 40;
            rectangle->Height = 40;
            rectangle->Fill = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
            return rectangle;
        };
        auto borderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        auto background = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(255, 0, 0, 255));
        const auto cornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(8);

        border = ref new xaml_controls::Border();
        border->Width = 100;
        border->Height = 100;
        border->BorderBrush = borderBrush;
        border->CornerRadius = cornerRadius;

        borderWithChild = ref new xaml_controls::Border();
        borderWithChild->Width = 100;
        borderWithChild->Height = 100;
        borderWithChild->BorderBrush = borderBrush;
        borderWithChild->CornerRadius = cornerRadius;
        borderWithChild->Child = makeChild();
        Canvas::SetLeft(borderWithChild, 120);

        borderWithBackground = ref new xaml_controls::Border();
        borderWithBackground->Width = 100;
        borderWithBackground->Height = 100;
        borderWithBackground->BorderBrush = borderBrush;
        borderWithBackground->Background = background;
        borderWithBackground->CornerRadius = cornerRadius;
        Canvas::SetLeft(borderWithBackground, 240);

        grid = ref new xaml_controls::Grid();
        grid->Width = 100;
        grid->Height = 100;
        grid->BorderBrush = borderBrush;
        grid->Background = background;
        grid->CornerRadius = cornerRadius;
        grid->Children->Append(makeChild());
        Canvas::SetLeft(grid, 360);

        contentPresenter = ref new xaml_controls::ContentPresenter();
        contentPresenter->Width = 100;
        contentPresenter->Height = 100;
        contentPresenter->BorderBrush = borderBrush;
        contentPresenter->Background = background;
        contentPresenter->CornerRadius = cornerRadius;
        contentPresenter->Content = makeChild();
        Canvas::SetLeft(contentPresenter, 480);

        setBorderThickness(0);

        Canvas^ rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(border);
        rootCanvas->Children->Append(borderWithChild);
        rootCanvas->Children->Append(borderWithBackground);
        rootCanvas->Children->Append(grid);
        rootCanvas->Children->Append(contentPresenter);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"ZeroThickness");

    LOG_OUTPUT(L"[A non-zero BorderThickness draws the outlines.]");
    RunOnUIThread([&]()
    {
        setBorderThickness(2);
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"NonZeroThickness");

    LOG_OUTPUT(L"[Back to a zero BorderThickness: the outline visuals are removed, and the tree matches the first one.]");
    RunOnUIThread([&]()
    {
        setBorderThickness(0);
    });

    TestServices::WindowHelper->WaitForIdle();
    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"ZeroThickness");
}

void BorderTests::RasterizationScale()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    RunOnUIThread([&]()
    {
        bool invalidArgThrown = false;

        xaml_controls::Border^ border = ref new xaml_controls::Border();
        try
        {
            border->RasterizationScale = 0;
        }
        catch (Platform::Exception^ e)
        {
            VERIFY_IS_TRUE(e->HResult == E_INVALIDARG);
            invalidArgThrown = true;
        }

        VERIFY_IS_TRUE(invalidArgThrown);
    });

    RunOnUIThread([&]()
    {
        bool invalidArgThrown = false;

        xaml_controls::Border^ border = ref new xaml_controls::Border();
        try
        {
            border->RasterizationScale = -1;
        }
        catch (Platform::Exception^ e)
        {
            VERIFY_IS_TRUE(e->HResult == E_INVALIDARG);
            invalidArgThrown = true;
        }

        VERIFY_IS_TRUE(invalidArgThrown);
    });

    RunOnUIThread([&]()
    {
        xaml_controls::Border^ border = ref new xaml_controls::Border();
        border->Width = 100;
        border->Height = 100;
        border->BorderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 20,20,20,20 });
        border->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(30);
        border->RasterizationScale = 2;

        xaml_controls::Border^ border2 = ref new xaml_controls::Border();
        border2->Width = 100;
        border2->Height = 100;
        border2->BorderBrush = ref new xaml_media::SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        border2->BorderThickness = xaml::Thickness({ 20,20,20,20 });
        border2->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(30);
        border2->RasterizationScale = 2;

        Canvas^ rootCanvas = ref new Canvas();
        rootCanvas->Children->Append(border);
        rootCanvas->Children->Append(border2);

        TestServices::WindowHelper->WindowContent = rootCanvas;
    });
    TestServices::WindowHelper->WaitForIdle();

    TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

Border^ BorderTests::MakeBorder(Panel^ parent, float width, float height, float x, float y)
{
    Border^ border = ref new Border();
    border->Width = width;
    border->Height = height;
    parent->Children->Append(border);
    Canvas::SetLeft(border, x);
    Canvas::SetTop(border, y);
    return border;
}

void BorderTests::AddBorderVariation(Panel^ parent, int x, xaml::Thickness thickness, xaml::CornerRadius cornerRadius, ImageBrush^ imageBrush)
{
    // Solid color border - collapsed nine grid
    {
        Border^ border = MakeBorder(parent, 100.0f, 60.0f, static_cast<float>(x), 0.0f);
        border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        border->BorderThickness = thickness;
        border->CornerRadius = cornerRadius;
    }

    // Gradient border - uncollapsed nine grid
    {
        Border^ border = MakeBorder(parent, 100.0f, 60.0f, static_cast<float>(x), 70.0f);
        border->BorderBrush = imageBrush;
        border->BorderThickness = thickness;
        border->CornerRadius = cornerRadius;
    }

    // Solid color background - collapsed nine grid
    {
        Border^ border = MakeBorder(parent, 100.0f, 60.0f, static_cast<float>(x), 140.0f);
        border->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
        border->BorderThickness = thickness;
        border->CornerRadius = cornerRadius;
    }

    // Gradient background - no nine grid
    {
        Border^ border = MakeBorder(parent, 100.0f, 60.0f, static_cast<float>(x), 210.0f);
        border->Background = imageBrush;
        border->BorderThickness = thickness;
        border->CornerRadius = cornerRadius;
    }

    // Solid color border + solid color background - collapsed nine grid for both
    {
        Border^ border = MakeBorder(parent, 100.0f, 60.0f, static_cast<float>(x), 280.0f);
        border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 128, 0, 0));
        border->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 128, 0));
        border->BorderThickness = thickness;
        border->CornerRadius = cornerRadius;
    }

    // Gradient border + solid color background - uncollapsed nine grid for border, no nine grid for background
    {
        Border^ border = MakeBorder(parent, 100.0f, 60.0f, static_cast<float>(x), 350.0f);
        border->BorderBrush = imageBrush;
        border->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 0, 255));
        border->BorderThickness = thickness;
        border->CornerRadius = cornerRadius;
    }
}

void BorderTests::NineGridOptimization()
{
    auto wh = TestServices::WindowHelper;
    auto u = TestServices::Utilities;

    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    wh->SetWindowSizeOverrideWithWindowScale(wf::Size(975, 615), 1.5f);

    Canvas^ rootCanvas;
    Border^ lose1, ^lose2, ^lose3, ^lose4;
    Border^ gain1, ^gain2, ^gain3, ^gain4;
    ImageBrush^ imageBrush;

    auto bitmapImageOpenedEvent = std::make_shared<Event>();
    auto imageOpenedRegistration = CreateSafeEventRegistration(BitmapImage, ImageOpened);

    auto uri = ref new Uri(GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\image\\80x80Checker.png");

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> Load an ImageBrush first.");

        BitmapImage^ bitmapImage = ref new BitmapImage();
        bitmapImage->UriSource = uri;
        imageOpenedRegistration.Attach(
            bitmapImage,
            ref new xaml::RoutedEventHandler([bitmapImageOpenedEvent](Platform::Object^ sender, xaml::RoutedEventArgs^)
        {
            LOG_OUTPUT(L"  > BitmapImage Opened Event Fired");
            bitmapImageOpenedEvent->Set();
        }));

        imageBrush = ref new ImageBrush();
        imageBrush->ImageSource = bitmapImage;
        imageBrush->Stretch = Stretch::Fill;

        rootCanvas = ref new Canvas();
        wh->WindowContent = rootCanvas;

        Border^ dummyBorder = MakeBorder(rootCanvas, 100.0f, 60.0f, 0.0f, 0.0f);
        dummyBorder->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(3);
        dummyBorder->BorderThickness = xaml::Thickness({ 3,3,3,3 });
        dummyBorder->BorderBrush = imageBrush;
    });
    bitmapImageOpenedEvent->WaitForDefault();
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"> Optimization variations.");
        rootCanvas->Children->Clear();

        // Nine grid without a mask - for avoiding overdraw in the center
        {
            Border^ border = MakeBorder(rootCanvas, 100.0f, 60.0f, 550.0f, 0.0f);
            border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
            border->BorderThickness = xaml::Thickness({ 1,1,1,1 });
        }

        // Nine grid with a mask just for the background - mask should be collapsed
        {
            Border^ border = MakeBorder(rootCanvas, 100.0f, 60.0f, 550.0f, 70.0f);
            border->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
            border->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(3);
        }

        // Nine grid with a mask, square insides
        AddBorderVariation(rootCanvas, 0, xaml::Thickness({ 10,10,10,10 }), xaml::CornerRadiusHelper::FromUniformRadius(3), imageBrush);

        // Nine grid with a mask, round insides
        AddBorderVariation(rootCanvas, 110, xaml::Thickness({ 10,10,10,10 }), xaml::CornerRadiusHelper::FromUniformRadius(10), imageBrush);

        // Nine grid with a mask, round + square insides
        AddBorderVariation(rootCanvas, 220, xaml::Thickness({ 20,20,20,20 }), xaml::CornerRadiusHelper::FromRadii(4, 8, 12, 16), imageBrush);

        // Degenerate border that's all round
        AddBorderVariation(rootCanvas, 330, xaml::Thickness({ 0,0,0,0 }), xaml::CornerRadiusHelper::FromUniformRadius(50), imageBrush);

        // Degenerate border that's all round
        AddBorderVariation(rootCanvas, 440, xaml::Thickness({ 20,20,20,20 }), xaml::CornerRadiusHelper::FromUniformRadius(20), imageBrush);
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);

    RunOnUIThread([&]()
    {
        rootCanvas->Children->Clear();

        lose1 = MakeBorder(rootCanvas, 150, 80, 0, 0);
        lose1->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
        lose1->CornerRadius =xaml::CornerRadiusHelper::FromUniformRadius(10);

        gain1 = MakeBorder(rootCanvas, 150, 80, 160, 0);
        gain1->Background = imageBrush;
        gain1->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);

        lose2 = MakeBorder(rootCanvas, 150, 80, 0, 90);
        lose2->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        lose2->BorderThickness = xaml::Thickness({ 10,10,10,10 });
        lose2->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);

        gain2 = MakeBorder(rootCanvas, 150, 80, 160, 90);
        gain2->BorderBrush = imageBrush;
        gain2->BorderThickness = xaml::Thickness({ 10,10,10,10 });
        gain2->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);

        lose3 = MakeBorder(rootCanvas, 150, 80, 0, 180);
        lose3->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        lose3->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
        lose3->BorderThickness = xaml::Thickness({ 10,10,10,10 });
        lose3->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);

        gain3 = MakeBorder(rootCanvas, 150, 80, 160, 180);
        gain3->BorderBrush = imageBrush;
        gain3->Background = imageBrush;
        gain3->BorderThickness = xaml::Thickness({ 10,10,10,10 });
        gain3->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);

        lose4 = MakeBorder(rootCanvas, 150, 80, 0, 270);
        lose4->BorderBrush = imageBrush;
        lose4->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
        lose4->BorderThickness = xaml::Thickness({ 10,10,10,10 });
        lose4->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);

        gain4 = MakeBorder(rootCanvas, 150, 80, 160, 270);
        gain4->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        gain4->Background = imageBrush;
        gain4->BorderThickness = xaml::Thickness({ 10,10,10,10 });
        gain4->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"1");

    RunOnUIThread([&]()
    {
        lose1->Background = imageBrush;
        gain1->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));

        lose2->BorderBrush = imageBrush;
        gain2->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));

        lose3->BorderBrush = imageBrush;
        lose3->Background = imageBrush;
        gain3->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        gain3->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));

        lose4->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        lose4->Background = imageBrush;
        gain4->BorderBrush = imageBrush;
        gain4->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
    });
    wh->WaitForIdle();

    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"2");

    RunOnUIThread([&]()
    {
        lose1->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
        gain1->Background = imageBrush;

        lose2->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        gain2->BorderBrush = imageBrush;

        lose3->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        lose3->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
        gain3->BorderBrush = imageBrush;
        gain3->Background = imageBrush;

        lose4->BorderBrush = imageBrush;
        lose4->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 255, 0));
        gain4->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        gain4->Background = imageBrush;
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly, L"3");

    RunOnUIThread([&]()
    {
        rootCanvas->Children->Clear();

        Border^ roundBorder = MakeBorder(rootCanvas, 100, 60, 0, 0);
        roundBorder->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        roundBorder->BorderThickness = xaml::Thickness({ 1,1,1,1 });
        roundBorder->CornerRadius = xaml::CornerRadiusHelper::FromRadii(4, 0, 0, 4);

        Border^ squareBorder = MakeBorder(rootCanvas, 100, 60, 110, 0);
        squareBorder->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        squareBorder->BorderThickness = xaml::Thickness({ 1,1,1,1 });
    });
    wh->WaitForIdle();
    // No surface comparison. Helix shows inconsistent AA differences in the rounded corner border alpha mask. The
    // thing we're testing here is that the square border correctly shows 1.333 insets (1.333 * 1.5 zoom scale = 2px),
    // which doesn't have to do with the mask anyway.
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison, L"4");
}

void BorderTests::NineGridOptimizationLayoutRounding()
{
    auto wh = TestServices::WindowHelper;
    auto u = TestServices::Utilities;

    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    RunOnUIThread([&]()
    {
        Canvas^ rootCanvas = ref new Canvas();
        wh->WindowContent = rootCanvas;

        Border^ border = MakeBorder(rootCanvas, 100, 60, 0, 0);
        border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 1,1,1,1 });
        border->CornerRadius = xaml::CornerRadiusHelper::FromRadii(4, 0, 0, 4);

        border = MakeBorder(rootCanvas, 100, 60, 110, 0);
        border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 1,1,1,1 });
        border->CornerRadius = xaml::CornerRadiusHelper::FromRadii(4, 0, 0, 4);
        border->UseLayoutRounding = false;
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

void BorderTests::AllBorderBorder()
{
    auto wh = TestServices::WindowHelper;
    auto u = TestServices::Utilities;

    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);

    RunOnUIThread([&]()
    {
        Canvas^ rootCanvas = ref new Canvas();
        wh->WindowContent = rootCanvas;
        Border^ border;

        // Degenerate border that's all border
        border = MakeBorder(rootCanvas, 100, 60, 0, 0);
        border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 40,40,40,40 }); // Total border thickness is 80, which is greater than the height of 60.

        // Degenerate border that's all border and is rounded
        border = MakeBorder(rootCanvas, 100, 60, 110, 0);
        border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(128, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 40,40,40,40 });
        border->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10); // Total border thickness is 80, which is greater than the height of 60.

        // Thin line drawn with a border, where the total border thickness equals the height
        border = MakeBorder(rootCanvas, 100, 2, 220, 0);
        border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
        border->BorderThickness = xaml::Thickness({ 1,1,1,1 });
    });
    wh->WaitForIdle();
    u->VerifyMockDCompOutput(MockDComp::SurfaceComparison::ReferencedOnly);
}

namespace
{
    namespace XmlDom = ::Windows::Data::Xml::Dom;

    // Saves the mock DComp tree with its surface ids and returns the surface id of every mask, in tree order. With
    // liveSurfaceIds, the dump includes every surface the device still has (not only those the tree references) and
    // returns their ids there.
    std::vector<std::wstring> ReadMaskSurfaceIds(Platform::String^ step, std::set<std::wstring>* liveSurfaceIds = nullptr)
    {
        wchar_t tempFolder[MAX_PATH + 1] = {};
        VERIFY_IS_GREATER_THAN(::GetTempPathW(ARRAYSIZE(tempFolder), tempFolder), 0ul);
        const std::wstring pathAndTestName = std::wstring(tempFolder) + L"BorderTests_IdenticalRoundedBordersShareMasks";
        const std::wstring extension = L".out.xml";
        const std::wstring filePath = pathAndTestName + L"." + step->Data() + extension;

        // The tree dump, and any surface images saved with it.
        auto deleteDumpFiles = [tempFolder = std::wstring(tempFolder), pattern = pathAndTestName + L"." + step->Data() + L".*"]()
        {
            WIN32_FIND_DATAW findData = {};
            wil::unique_hfind find(::FindFirstFileW(pattern.c_str(), &findData));
            if (find)
            {
                do
                {
                    ::DeleteFileW((tempFolder + findData.cFileName).c_str());
                } while (::FindNextFileW(find.get(), &findData));
            }
        };
        deleteDumpFiles();
        auto deleteDump = wil::scope_exit([&deleteDumpFiles]()
        {
            deleteDumpFiles();
        });

        HRESULT saveResult = E_UNEXPECTED;
        RunOnUIThread([&]()
        {
            try
            {
                auto hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
                if (hooks == nullptr)
                {
                    saveResult = E_POINTER;
                    return;
                }

                Microsoft::WRL::ComPtr<HostingCoverageXamlTestHooks::wfc::IVectorView<IInspectable*>> rootVisuals;
                hooks->GetAllRootVisualsNoRef(rootVisuals.ReleaseAndGetAddressOf());

                auto mockDevice = safe_cast<MockDComp::IMockDCompDevice2^>(TestServices::WindowHelper->MockDCompDevice);
                MockDComp::FileNameInfo fileNameInfo;
                fileNameInfo.pathAndTestName = ref new Platform::String(pathAndTestName.c_str());
                fileNameInfo.variation = step;
                fileNameInfo.extension = ref new Platform::String(extension.c_str());

                ::Windows::Foundation::Collections::IIterable<unsigned int>^ surfaceIds = nullptr;
                mockDevice->SaveToFile(
                    reinterpret_cast<::Windows::Foundation::Collections::IVectorView<Platform::Object^>^>(static_cast<IInspectable*>(rootVisuals.Get())),
                    fileNameInfo,
                    MockDComp::AnimationComparison::NoComparison,
                    liveSurfaceIds ? MockDComp::SurfaceComparison::AllSurfaces : MockDComp::SurfaceComparison::ReferencedOnly,
                    MockDComp::SaveToFileOptions::None,
                    &surfaceIds);
                if (liveSurfaceIds)
                {
                    // The ids can only be read on the UI thread.
                    for (auto it = surfaceIds->First(); it->HasCurrent; it->MoveNext())
                    {
                        liveSurfaceIds->insert(std::to_wstring(it->Current));
                    }
                }
                saveResult = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                saveResult = e->HResult;
            }
        });
        VERIFY_SUCCEEDED(saveResult);

        std::string utf8;
        {
            std::ifstream file(filePath, std::ios::binary);
            VERIFY_IS_TRUE(file.good());
            utf8.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        }
        VERIFY_IS_FALSE(utf8.empty());

        const int length = ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        VERIFY_IS_GREATER_THAN(length, 0);
        std::wstring xml(static_cast<size_t>(length), L'\0');
        VERIFY_ARE_EQUAL(length, ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), &xml[0], length));

        // LoadXml parses a UTF-16 string, so drop the UTF-8 encoding declaration.
        if (xml.compare(0, 5, L"<?xml") == 0)
        {
            const size_t declarationEnd = xml.find(L"?>");
            VERIFY_IS_TRUE(declarationEnd != std::wstring::npos);
            xml.erase(0, declarationEnd + 2);
        }

        auto document = ref new XmlDom::XmlDocument();
        document->LoadXml(ref new Platform::String(xml.c_str()));

        std::vector<std::wstring> ids;
        XmlDom::XmlNodeList^ maskSurfaces = document->SelectNodes(L"//MaskBrush/Mask//SurfaceBrush[@Surface]");
        for (unsigned int i = 0; i < maskSurfaces->Length; ++i)
        {
            ids.push_back(safe_cast<XmlDom::XmlElement^>(maskSurfaces->Item(i))->GetAttribute(L"Surface")->Data());
        }
        LOG_OUTPUT(L"Step %s: %u mask surfaces", step->Data(), static_cast<unsigned int>(ids.size()));
        return ids;
    }

    // Same, with surface ids computed from the surface content.
    std::vector<std::wstring> ReadMaskContentIds(Platform::String^ step)
    {
        SurfaceIdModeScopeGuard crc(MockDComp::SurfaceIdMode::CRC);
        return ReadMaskSurfaceIds(step);
    }

    size_t CountDistinct(const std::vector<std::wstring>& ids)
    {
        return std::set<std::wstring>(ids.begin(), ids.end()).size();
    }
}

void BorderTests::IdenticalRoundedBordersShareMasks()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    WEX::Common::String perfOptInValue;
    VERIFY_SUCCEEDED(WEX::TestExecution::TestData::TryGetValue(L"PerfOptIn", perfOptInValue));
    const bool perfOptIn = perfOptInValue.CompareNoCase(L"true") == 0;

    // Four identical borders, each with a background mask and an outline mask, in that order.
    std::vector<Border^> borders;
    RunOnUIThread([&]()
    {
        Canvas^ rootCanvas = ref new Canvas();
        for (int i = 0; i < 4; ++i)
        {
            Border^ border = MakeBorder(rootCanvas, 40, 30, 50.0f * i, 0);
            border->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(6);
            border->BorderThickness = xaml::ThicknessHelper::FromUniformLength(2);
            border->Background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 0, 255));
            border->BorderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
            borders.push_back(border);
        }
        TestServices::WindowHelper->WindowContent = rootCanvas;
    });
    TestServices::WindowHelper->WaitForIdle();

    // Verifies that only the masks of the given border changed (with sharing; without it a border keeps drawing into
    // its own masks when their size doesn't change).
    auto verifyOnlyBorderChanged = [](const std::vector<std::wstring>& before, const std::vector<std::wstring>& after, size_t border, bool expectNewMasks)
    {
        VERIFY_ARE_EQUAL(before.size(), after.size());
        for (size_t i = 0; i < after.size(); ++i)
        {
            const bool isChangedBorder = (i / 2) == border;
            VERIFY_ARE_EQUAL(!(isChangedBorder && expectNewMasks), after[i] == before[i]);
        }
    };

    const auto initial = ReadMaskSurfaceIds(L"1");
    VERIFY_ARE_EQUAL(8u, initial.size());
    VERIFY_ARE_EQUAL(perfOptIn ? 2u : 8u, CountDistinct(initial));

    // A different CornerRadius (and mask size) gives that border new masks, and leaves the masks of the others alone.
    RunOnUIThread([&]()
    {
        borders[1]->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(3);
    });
    TestServices::WindowHelper->WaitForIdle();

    const auto changed = ReadMaskSurfaceIds(L"2");
    VERIFY_ARE_EQUAL(perfOptIn ? 4u : 8u, CountDistinct(changed));
    verifyOnlyBorderChanged(initial, changed, 1, true);

    // Border 1 now owns its 9x9 masks (radius 3, thickness 2), which are cached but not shared. A thinner border keeps
    // the 9x9 mask (the insets stay 4 pixels), so the border draws the new content into its own masks, and the cache
    // must stop offering them for radius 3 and thickness 2: a new border with those values gets its own masks, with
    // the content it rasterizes without sharing.
    RunOnUIThread([&]()
    {
        borders[1]->BorderThickness = xaml::ThicknessHelper::FromUniformLength(1);
    });
    TestServices::WindowHelper->WaitForIdle();

    const auto redrawn = ReadMaskSurfaceIds(L"2b");
    VERIFY_ARE_EQUAL(8u, redrawn.size());
    verifyOnlyBorderChanged(changed, redrawn, 1, false);

    Border^ newBorder = nullptr;
    RunOnUIThread([&]()
    {
        auto rootCanvas = safe_cast<Canvas^>(TestServices::WindowHelper->WindowContent);
        newBorder = MakeBorder(rootCanvas, 40, 30, 200, 0);
        newBorder->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(3);
        newBorder->BorderThickness = xaml::ThicknessHelper::FromUniformLength(2);
        newBorder->Background = borders[1]->Background;
        newBorder->BorderBrush = borders[1]->BorderBrush;
    });
    TestServices::WindowHelper->WaitForIdle();

    const auto withNewBorder = ReadMaskSurfaceIds(L"2d");
    VERIFY_ARE_EQUAL(10u, withNewBorder.size());
    for (size_t i = 0; i < redrawn.size(); ++i)
    {
        VERIFY_ARE_EQUAL(redrawn[i], withNewBorder[i]);
    }
    for (size_t part = 0; part < 2; ++part)
    {
        VERIFY_ARE_NOT_EQUAL(withNewBorder[2 + part], withNewBorder[8 + part]);
    }

    {
        SurfaceIdModeScopeGuard crc(MockDComp::SurfaceIdMode::CRC);
        const auto newBorderContent = ReadMaskSurfaceIds(L"2e");
        VERIFY_ARE_EQUAL(10u, newBorderContent.size());

        Border^ unsharedBorder = nullptr;
        {
            RuntimeEnabledFeatureOverride perfOptInOff(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForcePerfOptIn, false);
            RunOnUIThread([&]()
            {
                auto rootCanvas = safe_cast<Canvas^>(TestServices::WindowHelper->WindowContent);
                unsharedBorder = MakeBorder(rootCanvas, 40, 30, 250, 0);
                unsharedBorder->CornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(3);
                unsharedBorder->BorderThickness = xaml::ThicknessHelper::FromUniformLength(2);
                unsharedBorder->Background = borders[1]->Background;
                unsharedBorder->BorderBrush = borders[1]->BorderBrush;
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        const auto withUnsharedBorder = ReadMaskSurfaceIds(L"2f");
        VERIFY_ARE_EQUAL(12u, withUnsharedBorder.size());
        for (size_t part = 0; part < 2; ++part)
        {
            // Same content as the border rasterized without sharing, different from border 1's thinner outline/background.
            VERIFY_ARE_EQUAL(withUnsharedBorder[10 + part], newBorderContent[8 + part]);
            VERIFY_ARE_NOT_EQUAL(newBorderContent[2 + part], newBorderContent[8 + part]);
        }

        RunOnUIThread([&]()
        {
            auto rootCanvas = safe_cast<Canvas^>(TestServices::WindowHelper->WindowContent);
            unsigned int index = 0;
            VERIFY_IS_TRUE(rootCanvas->Children->IndexOf(unsharedBorder, &index));
            rootCanvas->Children->RemoveAt(index);
            VERIFY_IS_TRUE(rootCanvas->Children->IndexOf(newBorder, &index));
            rootCanvas->Children->RemoveAt(index);
            unsharedBorder = nullptr;
            newBorder = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    // The cache doesn't keep masks alive once no element uses them: the frame after the new border was removed released
    // its masks. Every mask in the tree is listed, so the dump does list the surfaces that are alive.
    std::set<std::wstring> liveSurfaces;
    const auto beforeThinner = ReadMaskSurfaceIds(L"2g", &liveSurfaces);
    VERIFY_ARE_EQUAL(8u, beforeThinner.size());
    for (const auto& id : beforeThinner)
    {
        VERIFY_IS_TRUE(liveSurfaces.find(id) != liveSurfaces.end());
    }
    for (size_t part = 0; part < 2; ++part)
    {
        VERIFY_IS_TRUE(liveSurfaces.find(withNewBorder[8 + part]) == liveSurfaces.end());
    }
    const auto beforeThinnerContent = ReadMaskContentIds(L"2c");

    // A thinner border keeps the 15x15 mask (the insets stay 7 pixels) but changes its content: the shared masks are
    // not drawn into, the border gets its own.
    RunOnUIThread([&]()
    {
        borders[2]->BorderThickness = xaml::ThicknessHelper::FromUniformLength(1);
    });
    TestServices::WindowHelper->WaitForIdle();

    const auto thinner = ReadMaskSurfaceIds(L"3");
    VERIFY_ARE_EQUAL(perfOptIn ? 6u : 8u, CountDistinct(thinner));
    verifyOnlyBorderChanged(beforeThinner, thinner, 2, perfOptIn);
    const auto thinnerContent = ReadMaskContentIds(L"3c");
    for (size_t i = 0; i < thinnerContent.size(); ++i)
    {
        VERIFY_ARE_EQUAL((i / 2) != 2, thinnerContent[i] == beforeThinnerContent[i]);
    }

    // A border whose brush is animating doesn't share its masks. When its content changes at the same size it doesn't
    // draw into the masks it shared either.
    Microsoft::UI::Xaml::Media::Animation::Storyboard^ storyboard = nullptr;
    RunOnUIThread([&]()
    {
        auto animation = ref new Microsoft::UI::Xaml::Media::Animation::ColorAnimation();
        animation->To = ColorHelper::FromArgb(255, 0, 255, 0);
        animation->Duration = DurationHelper::FromTimeSpan(::Windows::Foundation::TimeSpan{ 3000000 });
        storyboard = ref new Microsoft::UI::Xaml::Media::Animation::Storyboard();
        Microsoft::UI::Xaml::Media::Animation::Storyboard::SetTarget(animation, borders[3]->Background);
        Microsoft::UI::Xaml::Media::Animation::Storyboard::SetTargetProperty(animation, L"Color");
        storyboard->Children->Append(animation);
        storyboard->Begin();
        borders[3]->BorderThickness = xaml::ThicknessHelper::FromUniformLength(1);
        borders[3]->Width = 44;
    });
    TestServices::WindowHelper->WaitForIdle();

    const auto animated = ReadMaskSurfaceIds(L"4");
    VERIFY_ARE_EQUAL(8u, animated.size());
    for (size_t i = 0; i < 6; ++i)
    {
        VERIFY_ARE_EQUAL(thinner[i], animated[i]);
    }
    for (size_t part = 0; part < 2; ++part)
    {
        // Border 3 no longer uses the masks of border 0 (it may share border 2's once its brush stops animating).
        VERIFY_ARE_NOT_EQUAL(animated[part], animated[6 + part]);
    }
    const auto animatedContent = ReadMaskContentIds(L"4c");
    for (size_t i = 0; i < 6; ++i)
    {
        VERIFY_ARE_EQUAL(thinnerContent[i], animatedContent[i]);
    }
    for (size_t part = 0; part < 2; ++part)
    {
        VERIFY_ARE_EQUAL(animatedContent[4 + part], animatedContent[6 + part]);
    }

    // Masks are created again at a new scale, and after a device loss. Borders 2 and 3 share once the brush animation is
    // stopped: their widths differ but their collapsed masks don't.
    RunOnUIThread([&]()
    {
        storyboard->Stop();
        storyboard = nullptr;
    });
    TestServices::WindowHelper->WaitForIdle();
    TestServices::WindowHelper->SetWindowSizeOverrideWithWindowScale(::Windows::Foundation::Size(400, 300), 2.0f);
    TestServices::WindowHelper->WaitForIdle();
    const auto scaled = ReadMaskSurfaceIds(L"5");
    VERIFY_ARE_EQUAL(8u, scaled.size());
    VERIFY_ARE_EQUAL(perfOptIn ? 6u : 8u, CountDistinct(scaled));
    // Every border's masks have new content (taken from the content, so this doesn't depend on how surface ids are
    // assigned): no border kept a mask of the old scale.
    const auto scaledContent = ReadMaskContentIds(L"5c");
    VERIFY_ARE_EQUAL(animatedContent.size(), scaledContent.size());
    for (size_t i = 0; i < scaledContent.size(); ++i)
    {
        VERIFY_ARE_NOT_EQUAL(animatedContent[i], scaledContent[i]);
    }

    TestServices::WindowHelper->SimulateDeviceLost();
    TestServices::WindowHelper->WaitForIdle();
    const auto recreated = ReadMaskSurfaceIds(L"6");
    VERIFY_ARE_EQUAL(8u, recreated.size());
    VERIFY_ARE_EQUAL(perfOptIn ? 6u : 8u, CountDistinct(recreated));

    // A shared mask has the same content as the masks borders rasterize for themselves: with surface ids taken from
    // the content, borders added without sharing get the ids of the existing ones.
    {
        SurfaceIdModeScopeGuard crc(MockDComp::SurfaceIdMode::CRC);
        const auto existing = ReadMaskSurfaceIds(L"7");
        VERIFY_ARE_EQUAL(8u, existing.size());

        RuntimeEnabledFeatureOverride perfOptInOff(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForcePerfOptIn, false);
        RunOnUIThread([&]()
        {
            auto rootCanvas = safe_cast<Canvas^>(TestServices::WindowHelper->WindowContent);
            for (int i = 0; i < 4; ++i)
            {
                Border^ border = MakeBorder(rootCanvas, static_cast<float>(borders[i]->Width), 30, 50.0f * i, 40);
                border->CornerRadius = borders[i]->CornerRadius;
                border->BorderThickness = borders[i]->BorderThickness;
                border->Background = borders[i]->Background;
                border->BorderBrush = borders[i]->BorderBrush;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        const auto all = ReadMaskSurfaceIds(L"8");
        VERIFY_ARE_EQUAL(16u, all.size());
        for (size_t i = 0; i < existing.size(); ++i)
        {
            VERIFY_ARE_EQUAL(existing[i], all[i]);
            VERIFY_ARE_EQUAL(existing[i], all[existing.size() + i]);
        }
    }

    RunOnUIThread([&]()
    {
        borders.clear();
    });
}

void BorderTests::RoundedBorderMasksDifferingInOneInput()
{
    WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree);
    WEX::Common::String perfOptInValue;
    VERIFY_SUCCEEDED(WEX::TestExecution::TestData::TryGetValue(L"PerfOptIn", perfOptInValue));
    const bool perfOptIn = perfOptInValue.CompareNoCase(L"true") == 0;

    // Border-like elements that differ from the first one in one input of the mask. Only the wider border has the same
    // collapsed masks.
    const int count = 8;
    auto addElements = [count](Canvas^ canvas, float top)
    {
        for (int i = 0; i < count; ++i)
        {
            FrameworkElement^ element = nullptr;
            const auto cornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(6);
            auto thickness = xaml::ThicknessHelper::FromUniformLength(i == 3 || i == 4 ? 1.5 : (i == 5 ? 1 : 2));
            auto background = ref new SolidColorBrush(ColorHelper::FromArgb(255, 0, 0, 255));
            auto borderBrush = ref new SolidColorBrush(ColorHelper::FromArgb(255, 255, 0, 0));
            if (i == 6)
            {
                auto grid = ref new Grid();
                grid->CornerRadius = cornerRadius;
                grid->BorderThickness = thickness;
                grid->Background = background;
                grid->BorderBrush = borderBrush;
                element = grid;
            }
            else if (i == 7)
            {
                auto presenter = ref new ContentPresenter();
                presenter->CornerRadius = cornerRadius;
                presenter->BorderThickness = thickness;
                presenter->Background = background;
                presenter->BorderBrush = borderBrush;
                element = presenter;
            }
            else
            {
                auto border = ref new Border();
                border->CornerRadius = cornerRadius;
                border->BorderThickness = thickness;
                border->Background = background;
                border->BorderBrush = borderBrush;
                border->BackgroundSizing = (i == 2) ? BackgroundSizing::OuterBorderEdge : BackgroundSizing::InnerBorderEdge;
                element = border;
            }
            element->Width = (i == 1) ? 60 : 40;
            element->Height = 30;
            element->UseLayoutRounding = (i != 4);
            Canvas::SetLeft(element, 70.0f * i);
            Canvas::SetTop(element, top);
            canvas->Children->Append(element);
        }
    };

    RunOnUIThread([&]()
    {
        Canvas^ rootCanvas = ref new Canvas();
        addElements(rootCanvas, 0);
        TestServices::WindowHelper->WindowContent = rootCanvas;
    });
    TestServices::WindowHelper->WaitForIdle();

    // Each element has a background mask and an outline mask, in that order.
    const auto ids = ReadMaskSurfaceIds(L"1");
    VERIFY_ARE_EQUAL(static_cast<size_t>(2 * count), ids.size());
    for (size_t i = 0; i < ids.size(); ++i)
    {
        for (size_t j = i + 1; j < ids.size(); ++j)
        {
            // Only element 1 (wider) shares with element 0, part by part.
            const bool shared = perfOptIn && i < 2 && j == i + 2;
            VERIFY_ARE_EQUAL(shared, ids[i] == ids[j]);
        }
    }

    // Every mask, shared or not, has the content these elements rasterize without sharing.
    SurfaceIdModeScopeGuard crc(MockDComp::SurfaceIdMode::CRC);
    const auto existing = ReadMaskSurfaceIds(L"2");
    {
        RuntimeEnabledFeatureOverride perfOptInOff(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForcePerfOptIn, false);
        RunOnUIThread([&]()
        {
            addElements(safe_cast<Canvas^>(TestServices::WindowHelper->WindowContent), 40);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    const auto all = ReadMaskSurfaceIds(L"3");
    VERIFY_ARE_EQUAL(2 * existing.size(), all.size());
    for (size_t i = 0; i < existing.size(); ++i)
    {
        VERIFY_ARE_EQUAL(existing[i], all[i]);
        VERIFY_ARE_EQUAL(existing[i], all[existing.size() + i]);
    }
}

} } } } } }
