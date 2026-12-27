// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "EllipseCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <cmath>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    bool IsClose(float expected, float actual, float tolerance)
    {
        return std::abs(expected - actual) <= tolerance;
    }

    void VerifyRect(const wf::Rect& actual, float x, float y, float width, float height, float tolerance = 0.05f)
    {
        LOG_OUTPUT(L"Expected {%f, %f, %f, %f}, actual {%f, %f, %f, %f}", x, y, width, height, actual.X, actual.Y, actual.Width, actual.Height);
        VERIFY_IS_TRUE(IsClose(x, actual.X, tolerance) && IsClose(y, actual.Y, tolerance)
            && IsClose(width, actual.Width, tolerance) && IsClose(height, actual.Height, tolerance));
    }

    void VerifySize(const wf::Size& actual, float width, float height)
    {
        LOG_OUTPUT(L"Expected (%f, %f), actual (%f, %f)", width, height, actual.Width, actual.Height);
        VERIFY_IS_TRUE(IsClose(width, actual.Width, 0.01f) && IsClose(height, actual.Height, 0.01f));
    }

    EllipseGeometry^ MakeEllipseGeometry(float centerX, float centerY, double radiusX, double radiusY, Transform^ transform)
    {
        auto geometry = ref new EllipseGeometry();
        geometry->Center = wf::Point(centerX, centerY);
        geometry->RadiusX = radiusX;
        geometry->RadiusY = radiusY;
        geometry->Transform = transform;
        return geometry;
    }

    xaml_shapes::Path^ AddFilledPath(Canvas^ canvas, Geometry^ geometry)
    {
        auto path = ref new xaml_shapes::Path();
        path->Fill = ref new SolidColorBrush(Microsoft::UI::Colors::Black);
        path->Data = geometry;
        canvas->Children->Append(path);
        return path;
    }

    bool IsPointHit(UIElement^ subtree, UIElement^ element, float x, float y)
    {
        const wf::Point hostPoint = element->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y));
        const bool hit = ContainsElement(VisualTreeHelper::FindElementsInHostCoordinates(hostPoint, subtree), element);
        LOG_OUTPUT(L"Local point (%f, %f) = host point (%.6f, %.6f) hit: %d", x, y, hostPoint.X, hostPoint.Y, hit ? 1 : 0);
        return hit;
    }
}

bool EllipseCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool EllipseCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool EllipseCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void EllipseCoverageIntegrationTests::UniformToFillEllipseMeasuresAgainstEveryAvailableSizeShape()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverride(wf::Size(400, 300));

    auto makeEllipse = [](Stretch stretch)
    {
        auto ellipse = ref new xaml_shapes::Ellipse();
        ellipse->Stretch = stretch;
        ellipse->Fill = ref new SolidColorBrush(Microsoft::UI::Colors::Black);
        return ellipse;
    };

    Canvas^ root = nullptr;
    xaml_shapes::Ellipse^ unbounded = nullptr;
    xaml_shapes::Ellipse^ heightBounded = nullptr;
    xaml_shapes::Ellipse^ widthBounded = nullptr;
    xaml_shapes::Ellipse^ bothBounded = nullptr;
    xaml_shapes::Ellipse^ fillStretch = nullptr;
    xaml_shapes::Ellipse^ noStretch = nullptr;
    xaml_shapes::Ellipse^ scrolled = nullptr;

    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        root->Width = 400;
        root->Height = 300;
        root->HorizontalAlignment = HorizontalAlignment::Left;
        root->VerticalAlignment = VerticalAlignment::Top;

        // A canvas measures its children without any bound.
        unbounded = makeEllipse(Stretch::UniformToFill);
        root->Children->Append(unbounded);

        // A horizontal stack panel has no bound on the width but a fixed height of 20.
        auto horizontal = ref new StackPanel();
        horizontal->Orientation = Orientation::Horizontal;
        horizontal->Height = 20;
        heightBounded = makeEllipse(Stretch::UniformToFill);
        horizontal->Children->Append(heightBounded);
        root->Children->Append(horizontal);

        // A vertical stack panel has no bound on the height but a fixed width of 40.
        auto vertical = ref new StackPanel();
        vertical->Orientation = Orientation::Vertical;
        vertical->Width = 40;
        widthBounded = makeEllipse(Stretch::UniformToFill);
        vertical->Children->Append(widthBounded);
        Canvas::SetLeft(vertical, 100);
        root->Children->Append(vertical);

        // Borders of a fixed size 40 x 20 bound both directions.
        auto bounded = ref new Border();
        bounded->Width = 40;
        bounded->Height = 20;
        bothBounded = makeEllipse(Stretch::UniformToFill);
        bounded->Child = bothBounded;
        Canvas::SetLeft(bounded, 200);
        root->Children->Append(bounded);

        auto otherStretches = ref new Border();
        otherStretches->Width = 40;
        otherStretches->Height = 20;
        fillStretch = makeEllipse(Stretch::Fill);
        otherStretches->Child = fillStretch;
        Canvas::SetLeft(otherStretches, 300);
        root->Children->Append(otherStretches);

        auto noStretchHost = ref new Border();
        noStretchHost->Width = 40;
        noStretchHost->Height = 20;
        noStretch = makeEllipse(Stretch::None);
        noStretchHost->Child = noStretch;
        Canvas::SetTop(noStretchHost, 100);
        root->Children->Append(noStretchHost);

        // A scroll viewer that scrolls in both directions measures its content without any bound.
        auto scroller = ref new ScrollViewer();
        scroller->Width = 100;
        scroller->Height = 100;
        scroller->HorizontalScrollBarVisibility = ScrollBarVisibility::Auto;
        scroller->VerticalScrollBarVisibility = ScrollBarVisibility::Auto;
        scrolled = makeEllipse(Stretch::UniformToFill);
        scroller->Content = scrolled;
        Canvas::SetTop(scroller, 200);
        root->Children->Append(scroller);

        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    wf::Size unboundedSize;
    wf::Size heightBoundedSize;
    wf::Size widthBoundedSize;
    wf::Size bothBoundedSize;
    wf::Size fillSize;
    wf::Size noStretchSize;
    wf::Size scrolledSize;
    RunOnUIThread([&]()
    {
        unboundedSize = unbounded->DesiredSize;
        heightBoundedSize = heightBounded->DesiredSize;
        widthBoundedSize = widthBounded->DesiredSize;
        bothBoundedSize = bothBounded->DesiredSize;
        fillSize = fillStretch->DesiredSize;
        noStretchSize = noStretch->DesiredSize;
        scrolledSize = scrolled->DesiredSize;
    });

    // Unbounded in both directions and no explicit size: nothing to fill.
    VerifySize(unboundedSize, 0, 0);
    // Also unbounded inside a scroll viewer that scrolls in both directions.
    VerifySize(scrolledSize, 0, 0);
    // Unbounded in one direction: square with the bounded side, whichever side that is.
    VerifySize(heightBoundedSize, 20, 20);
    VerifySize(widthBoundedSize, 40, 40);
    // Bounded in both directions: sized by the larger side, then clipped to the available size.
    VerifySize(bothBoundedSize, 40, 20);
    // Other stretch modes do not take the available size.
    VerifySize(fillSize, 0, 0);
    VerifySize(noStretchSize, 0, 0);

    RunOnUIThread([&]()
    {
        unbounded = nullptr;
        heightBounded = nullptr;
        widthBounded = nullptr;
        bothBounded = nullptr;
        fillStretch = nullptr;
        noStretch = nullptr;
        scrolled = nullptr;
        root->Children->Clear();
        root = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();
}

void EllipseCoverageIntegrationTests::UniformToFillEllipseMeasuredOutsideTheTreeWithOneUnboundedSideIsASquare()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrorReporting;

    struct MeasureResult
    {
        HRESULT hr = E_PENDING;
        wf::Size desired = { 0.0f, 0.0f };
    };
    MeasureResult unboundedWidth;
    MeasureResult unboundedHeight;

    RunOnUIThread([&]()
    {
        const auto measure = [](Orientation orientation, MeasureResult& result)
        {
            // A detached stack panel measures its child without a bound along its orientation; the panel's fixed size bounds
            // the other side (20 high for a horizontal panel, 40 wide for a vertical one). A fresh element per measurement.
            try
            {
                auto panel = ref new StackPanel();
                panel->Orientation = orientation;
                if (orientation == Orientation::Horizontal)
                {
                    panel->Height = 20;
                }
                else
                {
                    panel->Width = 40;
                }
                auto ellipse = ref new xaml_shapes::Ellipse();
                ellipse->Stretch = Stretch::UniformToFill;
                panel->Children->Append(ellipse);
                panel->Measure(wf::Size(400.0f, 300.0f));
                result.desired = ellipse->DesiredSize;
                result.hr = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                result.hr = e->HResult;
            }
        };
        measure(Orientation::Horizontal, unboundedWidth);
        measure(Orientation::Vertical, unboundedHeight);
    });

    LOG_OUTPUT(L"Unbounded width: hr 0x%08X; unbounded height: hr 0x%08X.",
        static_cast<unsigned int>(unboundedWidth.hr), static_cast<unsigned int>(unboundedHeight.hr));
    VERIFY_ARE_EQUAL(S_OK, unboundedWidth.hr);
    VERIFY_ARE_EQUAL(S_OK, unboundedHeight.hr);
    VerifySize(unboundedWidth.desired, 20, 20);
    VerifySize(unboundedHeight.desired, 40, 40);
}

void EllipseCoverageIntegrationTests::EllipseGeometryBoundsFollowScaleTranslateAndRotateTransforms()
{
    TestCleanupWrapper cleanup;

    struct BoundsCase
    {
        const wchar_t* name;
        wf::Rect expected;
        wf::Rect actual;
    };

    std::vector<BoundsCase> cases;
    RunOnUIThread([&]()
    {
        auto scale = ref new ScaleTransform();
        scale->ScaleX = 2;
        scale->ScaleY = 3;

        auto translate = ref new TranslateTransform();
        translate->X = 5;
        translate->Y = 7;

        auto group = ref new TransformGroup();
        group->Children = ref new TransformCollection();
        auto groupScale = ref new ScaleTransform();
        groupScale->ScaleX = 2;
        groupScale->ScaleY = 3;
        auto groupTranslate = ref new TranslateTransform();
        groupTranslate->X = 5;
        groupTranslate->Y = 7;
        group->Children->Append(groupScale);
        group->Children->Append(groupTranslate);

        auto rotate = ref new RotateTransform();
        rotate->Angle = 90;

        // The untransformed extent of the ellipse is {20, 30, 60, 20}.
        cases.push_back({ L"no transform", wf::Rect(20, 30, 60, 20), MakeEllipseGeometry(50, 40, 30, 10, nullptr)->Bounds });
        // Scale and translate transforms map the extent rectangle directly.
        cases.push_back({ L"identity scale", wf::Rect(20, 30, 60, 20), MakeEllipseGeometry(50, 40, 30, 10, ref new ScaleTransform())->Bounds });
        cases.push_back({ L"scale", wf::Rect(40, 90, 120, 60), MakeEllipseGeometry(50, 40, 30, 10, scale)->Bounds });
        cases.push_back({ L"translate", wf::Rect(25, 37, 60, 20), MakeEllipseGeometry(50, 40, 30, 10, translate)->Bounds });
        cases.push_back({ L"scale then translate", wf::Rect(45, 97, 120, 60), MakeEllipseGeometry(50, 40, 30, 10, group)->Bounds });
        // A quarter turn about the origin swaps the radii and moves the center from (50, 40) to (-40, 50).
        cases.push_back({ L"rotate", wf::Rect(-50, 20, 20, 60), MakeEllipseGeometry(50, 40, 30, 10, rotate)->Bounds });
        // The sign of a radius does not change the shape of the ellipse, with or without a rotation.
        cases.push_back({ L"rotate, both radii negative", wf::Rect(-50, 20, 20, 60), MakeEllipseGeometry(50, 40, -30, -10, rotate)->Bounds });
        cases.push_back({ L"rotate, negative RadiusX", wf::Rect(-50, 20, 20, 60), MakeEllipseGeometry(50, 40, -30, 10, rotate)->Bounds });
        cases.push_back({ L"rotate, negative RadiusY", wf::Rect(-50, 20, 20, 60), MakeEllipseGeometry(50, 40, 30, -10, rotate)->Bounds });
    });

    VERIFY_ARE_EQUAL(9u, static_cast<unsigned int>(cases.size()));
    for (const auto& c : cases)
    {
        LOG_OUTPUT(L"%s", c.name);
        VerifyRect(c.actual, c.expected.X, c.expected.Y, c.expected.Width, c.expected.Height);
    }
}

void EllipseCoverageIntegrationTests::EllipseGeometryNegativeRadiiRenderLikePositiveRadii()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverride(wf::Size(500, 300));

    const int c_cell = 100;
    const double c_signs[4][2] = { { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };

    Canvas^ root = nullptr;
    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        root->Width = 4 * c_cell;
        root->Height = c_cell;
        root->HorizontalAlignment = HorizontalAlignment::Left;
        root->VerticalAlignment = VerticalAlignment::Top;
        root->Background = ref new SolidColorBrush(Microsoft::UI::Colors::White);

        // Four identical dashed ellipses in cells side by side; they differ only in the sign of the radii. The dashes
        // are 6 pixels long, and half of the perimeter (about 79 pixels) is not a multiple of their 12 pixel period, so
        // an ellipse that starts or runs the other way around gets visibly different dashes.
        for (int i = 0; i < 4; ++i)
        {
            auto path = ref new xaml_shapes::Path();
            path->Data = MakeEllipseGeometry(50, 50, 30 * c_signs[i][0], 20 * c_signs[i][1], nullptr);
            path->Stroke = ref new SolidColorBrush(Microsoft::UI::Colors::Black);
            path->StrokeThickness = 4;
            path->StrokeDashArray = ref new DoubleCollection();
            path->StrokeDashArray->Append(1.5);
            path->StrokeDashArray->Append(1.5);
            path->Width = c_cell;
            path->Height = c_cell;
            Canvas::SetLeft(path, i * c_cell);
            root->Children->Append(path);
        }
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    auto pixels = CaptureElementWhen(root, 4.0 * c_cell, 80, 50, [](uint32_t color) { return !IsNearColor(color, 0xFFFFFFFF); });

    // The reference ellipse shows dashes: some of its pixels are dark and some pixels around its perimeter are not.
    int darkPixels = 0;
    int mismatches[4] = {};
    for (int y = 0; y < c_cell; ++y)
    {
        for (int x = 0; x < c_cell; ++x)
        {
            const uint32_t reference = pixels->At(x, y);
            if (IsNearColor(reference, 0xFF000000, 60))
            {
                ++darkPixels;
            }
            for (int i = 1; i < 4; ++i)
            {
                if (!IsNearColor(pixels->At(x + i * c_cell, y), reference))
                {
                    ++mismatches[i];
                }
            }
        }
    }
    LOG_OUTPUT(L"Dark pixels in the reference cell: %d; mismatches with negative RadiusX: %d, negative RadiusY: %d, both negative: %d",
        darkPixels, mismatches[1], mismatches[2], mismatches[3]);
    VERIFY_IS_TRUE(darkPixels > 200, L"The reference ellipse is drawn");
    VERIFY_ARE_EQUAL(0, mismatches[1], L"Negative RadiusX renders like the positive radii");
    VERIFY_ARE_EQUAL(0, mismatches[2], L"Negative RadiusY renders like the positive radii");
    VERIFY_ARE_EQUAL(0, mismatches[3], L"Two negative radii render like the positive radii");

    RunOnUIThread([&]()
    {
        root->Children->Clear();
        root = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();
}

void EllipseCoverageIntegrationTests::EllipseGeometryDashedStrokeHitTestingIgnoresTheSignOfTheRadii()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverride(wf::Size(500, 300));

    const int c_cell = 100;
    const double c_signs[4][2] = { { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };

    Canvas^ root = nullptr;
    std::vector<xaml_shapes::Path^> paths;
    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        root->Width = 4 * c_cell;
        root->Height = c_cell;
        root->HorizontalAlignment = HorizontalAlignment::Left;
        root->VerticalAlignment = VerticalAlignment::Top;

        // Four identical ellipses (about 159 pixels around) that differ only in the sign of the radii. The stroke is 4
        // pixels thick and has one dash of 5 thicknesses (20 pixels) followed by a gap of 35 thicknesses, so exactly one
        // stretch of the outline, from the start of the figure on, is stroked.
        for (int i = 0; i < 4; ++i)
        {
            auto path = ref new xaml_shapes::Path();
            path->Data = MakeEllipseGeometry(50, 50, 30 * c_signs[i][0], 20 * c_signs[i][1], nullptr);
            path->Stroke = ref new SolidColorBrush(Microsoft::UI::Colors::Black);
            path->StrokeThickness = 4;
            path->StrokeDashArray = ref new DoubleCollection();
            path->StrokeDashArray->Append(5);
            path->StrokeDashArray->Append(35);
            path->Width = c_cell;
            path->Height = c_cell;
            Canvas::SetLeft(path, i * c_cell);
            root->Children->Append(path);
            paths.push_back(path);
        }
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    struct StrokeProbe
    {
        const wchar_t* name;
        float x;
        float y;
        bool expected;
    };
    // Points on the outline: the right end, 6 pixels along the outline from it downwards (t = 0.3 of the parameter) and
    // upwards, and the left end. The dash covers the right end and the first 20 pixels downwards.
    const StrokeProbe probes[] =
    {
        { L"right end", 80.0f, 50.0f, true },
        { L"6 pixels down from the right end", 78.66f, 55.91f, true },
        { L"6 pixels up from the right end", 78.66f, 44.09f, false },
        { L"left end", 20.0f, 50.0f, false },
    };

    struct StrokeHit
    {
        int cell;
        const wchar_t* name;
        bool expected;
        bool actual;
    };
    std::vector<StrokeHit> hits;
    RunOnUIThread([&]()
    {
        for (int i = 0; i < 4; ++i)
        {
            for (const auto& probe : probes)
            {
                hits.push_back({ i, probe.name, probe.expected, IsPointHit(root, paths[i], probe.x, probe.y) });
            }
        }
        paths.clear();
        root->Children->Clear();
        root = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();

    VERIFY_ARE_EQUAL(16u, static_cast<unsigned int>(hits.size()));
    for (const auto& hit : hits)
    {
        wchar_t message[160] = {};
        swprintf_s(message, L"%s (radii signs %+d, %+d)", hit.name, static_cast<int>(c_signs[hit.cell][0]), static_cast<int>(c_signs[hit.cell][1]));
        VERIFY_ARE_EQUAL(hit.expected, hit.actual, message);
    }
}

void EllipseCoverageIntegrationTests::EllipseGeometryFillHitTestingHonorsRadiiAndTransforms()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    Canvas^ root = nullptr;
    xaml_shapes::Path^ plain = nullptr;
    xaml_shapes::Path^ zeroRadius = nullptr;
    xaml_shapes::Path^ translated = nullptr;
    xaml_shapes::Path^ scaled = nullptr;
    xaml_shapes::Path^ singular = nullptr;

    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        root->Width = 400;
        root->Height = 300;
        root->HorizontalAlignment = HorizontalAlignment::Left;
        root->VerticalAlignment = VerticalAlignment::Top;

        auto translate = ref new TranslateTransform();
        translate->X = 100;
        auto scale = ref new ScaleTransform();
        scale->ScaleX = 2;
        auto flatten = ref new ScaleTransform();
        flatten->ScaleX = 0;

        plain = AddFilledPath(root, MakeEllipseGeometry(50, 40, 30, 10, nullptr));
        plain->Width = 300;
        plain->Height = 80;
        zeroRadius = AddFilledPath(root, MakeEllipseGeometry(50, 40, 0, 10, nullptr));
        // The elements below have a size that contains the probed points, so the hit test reaches their geometry (an
        // element without size, like a path around nothing, is rejected before its geometry is asked).
        zeroRadius->Width = 100;
        zeroRadius->Height = 80;
        translated = AddFilledPath(root, MakeEllipseGeometry(50, 40, 30, 10, translate));
        translated->Width = 300;
        translated->Height = 80;
        scaled = AddFilledPath(root, MakeEllipseGeometry(50, 40, 30, 10, scale));
        scaled->Width = 300;
        scaled->Height = 80;
        singular = AddFilledPath(root, MakeEllipseGeometry(50, 40, 30, 10, flatten));
        singular->Width = 100;
        singular->Height = 80;
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    struct HitCase
    {
        const wchar_t* name;
        bool expected;
        bool actual;
    };

    std::vector<HitCase> cases;
    RunOnUIThread([&]()
    {
        auto probe = [&](const wchar_t* name, xaml_shapes::Path^ path, float x, float y, bool expected)
        {
            cases.push_back({ name, expected, IsPointHit(root, path, x, y) });
        };

        // No transform: inside the ellipse is hit, the corners of its bounding box are not.
        probe(L"plain, center", plain, 50, 40, true);
        probe(L"plain, near the right end", plain, 79, 40, true);
        probe(L"plain, near the bottom", plain, 50, 49, true);
        probe(L"plain, beyond the right end", plain, 81, 40, false);
        probe(L"plain, corner of the bounding box", plain, 75, 47, false);
        probe(L"plain, other corner of the bounding box", plain, 25, 33, false);

        // A zero radius encloses nothing, even at the center point.
        probe(L"zero radius, center", zeroRadius, 50, 40, false);
        probe(L"zero radius, below the center", zeroRadius, 50, 45, false);

        // The translation moves the hit area from x 20..80 to x 120..180.
        probe(L"translated, new center", translated, 150, 40, true);
        probe(L"translated, near the right end", translated, 175, 40, true);
        probe(L"translated, beyond the right end", translated, 185, 40, false);
        probe(L"translated, old center", translated, 50, 40, false);

        // The horizontal scale doubles the radius and the center: x 40..160.
        probe(L"scaled, new center", scaled, 100, 40, true);
        probe(L"scaled, near the right end", scaled, 155, 40, true);
        probe(L"scaled, near the left end", scaled, 45, 40, true);
        probe(L"scaled, beyond the right end", scaled, 165, 40, false);
        probe(L"scaled, beyond the left end", scaled, 35, 40, false);
        probe(L"scaled, below the vertical extent", scaled, 100, 52, false);

        // A geometry transform that collapses an axis cannot be inverted and never hits.
        probe(L"singular, center", singular, 50, 40, false);
        probe(L"singular, left", singular, 0, 40, false);

        plain = nullptr;
        zeroRadius = nullptr;
        translated = nullptr;
        scaled = nullptr;
        singular = nullptr;
        root = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();

    VERIFY_ARE_EQUAL(20u, static_cast<unsigned int>(cases.size()));
    for (const auto& c : cases)
    {
        LOG_OUTPUT(L"%s: expected %d", c.name, c.expected ? 1 : 0);
        VERIFY_ARE_EQUAL(c.expected, c.actual, c.name);
    }
}

void EllipseCoverageIntegrationTests::StrokedEllipseGeometryWithoutFillAreaIsHitOnlyOnItsStroke()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    Canvas^ root = nullptr;
    xaml_shapes::Path^ zeroRadius = nullptr;
    xaml_shapes::Path^ singular = nullptr;

    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        root->Width = 400;
        root->Height = 300;
        root->HorizontalAlignment = HorizontalAlignment::Left;
        root->VerticalAlignment = VerticalAlignment::Top;

        const auto addStrokedPath = [&root](Geometry^ geometry, double left)
        {
            auto path = AddFilledPath(root, geometry);
            path->Stroke = ref new SolidColorBrush(Microsoft::UI::Colors::Black);
            path->StrokeThickness = 10;
            Canvas::SetLeft(path, left);
            return path;
        };

        // A zero RadiusX collapses the ellipse to a vertical line from (50, 30) to (50, 50); its stroke gives the path an
        // area, so the hit test reaches the fill of the geometry.
        zeroRadius = addStrokedPath(MakeEllipseGeometry(50, 40, 0, 10, nullptr), 0);

        // A geometry transform with ScaleX 0 collapses the ellipse onto x = 0, from (0, 30) to (0, 50).
        auto flatten = ref new ScaleTransform();
        flatten->ScaleX = 0;
        singular = addStrokedPath(MakeEllipseGeometry(50, 40, 30, 10, flatten), 200);
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    struct HitCase
    {
        const wchar_t* name;
        bool expected;
        bool actual;
    };

    std::vector<HitCase> cases;
    RunOnUIThread([&]()
    {
        auto probe = [&](const wchar_t* name, xaml_shapes::Path^ path, float x, float y, bool expected)
        {
            cases.push_back({ name, expected, IsPointHit(root, path, x, y) });
        };

        // The stroke around the collapsed outline is hit; where the fill of a 30 x 10 ellipse would be, nothing is.
        probe(L"zero radius, on the line", zeroRadius, 50, 40, true);
        probe(L"zero radius, inside the stroke", zeroRadius, 53, 40, true);
        probe(L"zero radius, beside the stroke", zeroRadius, 70, 40, false);
        probe(L"flattened, on the line", singular, 0, 40, true);
        probe(L"flattened, beside the stroke", singular, 30, 40, false);

        zeroRadius = nullptr;
        singular = nullptr;
        root->Children->Clear();
        root = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();

    VERIFY_ARE_EQUAL(5u, static_cast<unsigned int>(cases.size()));
    for (const auto& c : cases)
    {
        LOG_OUTPUT(L"%s: expected %d, actual %d", c.name, c.expected ? 1 : 0, c.actual ? 1 : 0);
    }
    for (const auto& c : cases)
    {
        VERIFY_ARE_EQUAL(c.expected, c.actual, c.name);
    }
}

} } } } } }
