// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ShapeLayoutCoverageIntegrationTests.h"
#include "../HitTestCoverageHelpers.h"
#include "../CoverageScenarioSharedHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <GuardedUIThreadHelpers.h>
#include <WUCRenderingScopeGuard.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>
#undef GetCurrentTime

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Shapes;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

using ::Microsoft::WRL::ComPtr;

namespace
{
    using Common::Guarded::RunOnUIThread;

    const wchar_t c_ns[] = L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

    std::wstring Replace(std::wstring text, const std::wstring& token, const std::wstring& value)
    {
        const size_t at = text.find(token);
        if (at != std::wstring::npos)
        {
            text.replace(at, token.size(), value);
        }
        return text;
    }

    // Markup shown as the window content until the scene goes out of scope.
    class Scene
    {
    public:
        // The root element declares {NS}, which is replaced by the namespaces.
        explicit Scene(const std::wstring& markup)
        {
            const auto& wh = TestServices::WindowHelper;
            wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);
            RunOnUIThread([&]()
            {
                m_root = safe_cast<FrameworkElement^>(XamlReader::Load(ref new Platform::String(Replace(markup, L"{NS}", c_ns).c_str())));
                wh->WindowContent = m_root;
            });
            wh->WaitForIdle();
        }

        ~Scene()
        {
            ReleaseOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = nullptr;
                m_root = nullptr;
            });
        }

        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        // UI thread only.
        FrameworkElement^ Root() const { return m_root; }

        template <typename T>
        T^ Find(const wchar_t* name) const
        {
            return safe_cast<T^>(m_root->FindName(ref new Platform::String(name)));
        }

        wf::Size ActualSizeOf(const wchar_t* name) const
        {
            wf::Size size;
            RunOnUIThread([&]()
            {
                auto element = Find<FrameworkElement>(name);
                size = wf::Size(static_cast<float>(element->ActualWidth), static_cast<float>(element->ActualHeight));
            });
            return size;
        }

    private:
        FrameworkElement^ m_root;
    };

    struct ExpectedSize
    {
        float width;
        float height;
    };

    void VerifySize(const std::wstring& what, wf::Size actual, ExpectedSize expected)
    {
        LOG_OUTPUT(L"%s: actual %.2fx%.2f, expected %.2fx%.2f", what.c_str(), actual.Width, actual.Height, expected.width, expected.height);
        VERIFY_IS_TRUE(std::fabs(actual.Width - expected.width) < 0.01f);
        VERIFY_IS_TRUE(std::fabs(actual.Height - expected.height) < 0.01f);
    }

    const wchar_t* const c_stretchNames[] = { L"Fill", L"Uniform", L"UniformToFill", L"None" };
}

bool ShapeLayoutCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool ShapeLayoutCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool ShapeLayoutCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void ShapeLayoutCoverageIntegrationTests::VerifyDashedRectangleStrokeBoundsStopWhereNoDashTouchesTheSide()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

    // Rectangles of 208x12 with a pen of 4 around the outline of 204x8. The dashes of 12 (3 times the pen) are longer than
    // the 8 high sides, so the stroke may not touch every side: the bounds of the stroke are then worked out from
    // the dashes, and the right side, which falls into a gap, does not widen them. With dashes of 4 (1 times the pen) a dash
    // touches every side, and the bounds are the outline widened by the pen like those of the solid stroke.
    Scene scene(L"<Canvas {NS} Width='800' Height='600'>"
        L"<Rectangle x:Name='solid' Stroke='Red' StrokeThickness='4' Width='208' Height='12' Canvas.Left='10' Canvas.Top='10'/>"
        L"<Rectangle x:Name='longDashes' Stroke='Red' StrokeThickness='4' StrokeDashArray='3 3' Width='208' Height='12' Canvas.Left='10' Canvas.Top='60'/>"
        L"<Rectangle x:Name='shortDashes' Stroke='Red' StrokeThickness='4' StrokeDashArray='1 1' Width='208' Height='12' Canvas.Left='10' Canvas.Top='110'/>"
        L"</Canvas>");

    struct Expected
    {
        const wchar_t* name;
        int width;
        int height;
    };
    for (const Expected& expected : { Expected{ L"solid", 208, 12 }, Expected{ L"shortDashes", 208, 12 }, Expected{ L"longDashes", 206, 12 } })
    {
        UIElement^ element = nullptr;
        RunOnUIThread([&]() { element = scene.Find<UIElement>(expected.name); });
        // The capture is cropped to the bounds of what is rendered.
        auto capture = CaptureElement(element, 1.0);
        LOG_OUTPUT(L"%s: capture %dx%d, expected %dx%d", expected.name, capture->width, capture->height, expected.width, expected.height);
        VERIFY_ARE_EQUAL(expected.width, capture->width);
        VERIFY_ARE_EQUAL(expected.height, capture->height);
    }
}

void ShapeLayoutCoverageIntegrationTests::VerifyRectangleAndEllipseStretchModesShapeTheHitTestArea()
{
    TestCleanupWrapper cleanup;

    // Rectangles in the left column and ellipses in the right one, a row per stretch mode; all 200x100.
    std::wstring markup = L"<Canvas {NS} Width='800' Height='600'>";
    const wchar_t* const kinds[] = { L"Rectangle", L"Ellipse" };
    for (int kind = 0; kind < 2; ++kind)
    {
        for (int stretch = 0; stretch < 4; ++stretch)
        {
            markup += std::wstring(L"<") + kinds[kind] + L" x:Name='" + kinds[kind] + c_stretchNames[stretch] + L"' Fill='Red' Width='200' Height='100' Stretch='" + c_stretchNames[stretch] +
                L"' Canvas.Left='" + std::to_wstring(kind * 300) + L"' Canvas.Top='" + std::to_wstring(stretch * 130) + L"'/>";
        }
    }
    markup += L"</Canvas>";
    Scene scene(markup);

    // Points in the coordinates of the element and whether the rectangle and the ellipse are hit at them.
    struct Probe
    {
        float x;
        float y;
        bool rectangle;
        bool ellipse;
    };
    const std::vector<Probe> probes[4] = {
        // Fill: the whole 200x100 element; the ellipse is inscribed in it.
        { { 10, 10, true, false }, { 190, 90, true, false }, { 100, 50, true, true }, { 5, 50, true, true }, { 195, 50, true, true }, { 210, 50, false, false }, { 100, 110, false, false } },
        // Uniform: the largest square (circle of diameter 100) at the origin.
        { { 10, 10, true, false }, { 90, 90, true, false }, { 10, 90, true, false }, { 50, 50, true, true }, { 80, 50, true, true }, { 50, 95, true, true },
          { 110, 50, false, false }, { 190, 50, false, false } },
        // UniformToFill: a 200x200 square (circle of radius 100 around (100, 100)), cut off by the element bounds.
        { { 10, 10, true, false }, { 190, 10, true, false }, { 100, 10, true, true }, { 100, 50, true, true }, { 30, 90, true, true }, { 190, 90, true, true }, { 5, 50, true, false },
          { 210, 50, false, false } },
        // None: the shape has no area.
        { { 100, 50, false, false }, { 10, 10, false, false }, { 190, 90, false, false }, { 1, 1, false, false } },
    };

    HitChecker checker;
    std::vector<wf::Size> sizes;
    RunOnUIThread([&]()
    {
        for (int kind = 0; kind < 2; ++kind)
        {
            for (int stretch = 0; stretch < 4; ++stretch)
            {
                const std::wstring name = std::wstring(kinds[kind]) + c_stretchNames[stretch];
                auto shape = scene.Find<FrameworkElement>(name.c_str());
                sizes.push_back(wf::Size(static_cast<float>(shape->ActualWidth), static_cast<float>(shape->ActualHeight)));
                for (const Probe& probe : probes[stretch])
                {
                    checker.Expect(IsPointHit(scene.Root(), shape, probe.x, probe.y), kind == 0 ? probe.rectangle : probe.ellipse, DescribePoint(name.c_str(), probe.x, probe.y));
                }
            }
        }
    });

    // The Stretch mode does not change the layout size of a shape with an explicit size.
    VERIFY_ARE_EQUAL(static_cast<size_t>(8), sizes.size());
    for (const wf::Size& size : sizes)
    {
        VERIFY_ARE_EQUAL(200.0f, size.Width);
        VERIFY_ARE_EQUAL(100.0f, size.Height);
    }
    checker.Verify(54);
}

void ShapeLayoutCoverageIntegrationTests::VerifyRectangleAndEllipseUniformToFillMeasureUsesTheLargerBoundedDimension()
{
    TestCleanupWrapper cleanup;

    struct Case
    {
        const wchar_t* name;
        const wchar_t* stretch;
        const wchar_t* container;   // {SHAPE} is replaced by the shape
        const wchar_t* sizeAttributes;
        ExpectedSize expected;
    };
    const Case cases[] = {
        // Bounded in both dimensions: a square of the larger one, even if the cell is smaller than that in one of them.
        { L"tall cell", L"UniformToFill", L"<Grid {NS} Width='100' Height='200'>{SHAPE}</Grid>", L"", { 200, 200 } },
        { L"wide cell", L"UniformToFill", L"<Grid {NS} Width='200' Height='50'>{SHAPE}</Grid>", L"", { 200, 200 } },
        { L"small square cell", L"UniformToFill", L"<Grid {NS} Width='50' Height='50'>{SHAPE}</Grid>", L"", { 50, 50 } },
        { L"large square cell", L"UniformToFill", L"<Grid {NS} Width='300' Height='300'>{SHAPE}</Grid>", L"", { 300, 300 } },
        // Bounded in one dimension: a square of that one.
        { L"vertical stack of width 200", L"UniformToFill", L"<StackPanel {NS} Width='200'>{SHAPE}</StackPanel>", L"", { 200, 200 } },
        { L"horizontal stack of height 100", L"UniformToFill", L"<StackPanel {NS} Orientation='Horizontal' Height='100'>{SHAPE}</StackPanel>", L"", { 100, 100 } },
        // Unbounded in both dimensions: the shape is as large as its own explicit size, which is 0 if unset.
        { L"canvas", L"UniformToFill", L"<Canvas {NS}>{SHAPE}</Canvas>", L"", { 0, 0 } },
        { L"canvas with a width", L"UniformToFill", L"<Canvas {NS}>{SHAPE}</Canvas>", L"Width='60'", { 60, 0 } },
        { L"canvas with a height", L"UniformToFill", L"<Canvas {NS}>{SHAPE}</Canvas>", L"Height='40'", { 0, 40 } },
        // The other stretch modes of an unsized shape in the same cell are empty.
        { L"Fill in a cell", L"Fill", L"<Grid {NS} Width='100' Height='200'>{SHAPE}</Grid>", L"", { 0, 0 } },
        { L"Uniform in a cell", L"Uniform", L"<Grid {NS} Width='100' Height='200'>{SHAPE}</Grid>", L"", { 0, 0 } },
        { L"None in a cell", L"None", L"<Grid {NS} Width='100' Height='200'>{SHAPE}</Grid>", L"", { 0, 0 } },
    };

    for (const wchar_t* kind : { L"Rectangle", L"Ellipse" })
    {
        for (const Case& c : cases)
        {
            const std::wstring shape = std::wstring(L"<") + kind + L" x:Name='shape' Fill='Red' Stretch='" + c.stretch + L"' HorizontalAlignment='Left' VerticalAlignment='Top' " + c.sizeAttributes + L"/>";
            Scene scene(Replace(c.container, L"{SHAPE}", shape));
            // The root is the container: x:Name of the shape resolves in its namescope.
            VerifySize(std::wstring(kind) + L" in " + c.name, scene.ActualSizeOf(L"shape"), c.expected);
        }
    }
}

void ShapeLayoutCoverageIntegrationTests::VerifyPathStretchSizesInBoundedAndUnboundedContainers()
{
    TestCleanupWrapper cleanup;

    struct Case
    {
        const wchar_t* name;
        const wchar_t* container;
        ExpectedSize expected[4];   // for Fill, Uniform, UniformToFill and None
    };
    // The path's geometry is 100x50, so the Grid cells have a larger scale in one dimension, in the other, or in both equally.
    const Case cases[] = {
        { L"cell 100x200", L"<Grid {NS} Width='100' Height='200'>{SHAPE}</Grid>", { { 100, 200 }, { 100, 50 }, { 400, 200 }, { 100, 50 } } },
        { L"cell 200x50", L"<Grid {NS} Width='200' Height='50'>{SHAPE}</Grid>", { { 200, 50 }, { 100, 50 }, { 200, 100 }, { 100, 50 } } },
        { L"cell 50x50", L"<Grid {NS} Width='50' Height='50'>{SHAPE}</Grid>", { { 50, 50 }, { 50, 25 }, { 100, 50 }, { 100, 50 } } },
        { L"cell 300x300", L"<Grid {NS} Width='300' Height='300'>{SHAPE}</Grid>", { { 300, 300 }, { 300, 150 }, { 600, 300 }, { 100, 50 } } },
        // One dimension is unbounded in a StackPanel: only the bounded one is stretched.
        { L"vertical stack of width 200", L"<StackPanel {NS} Width='200'>{SHAPE}</StackPanel>", { { 200, 50 }, { 200, 100 }, { 200, 100 }, { 100, 50 } } },
        { L"horizontal stack of height 100", L"<StackPanel {NS} Orientation='Horizontal' Height='100'>{SHAPE}</StackPanel>", { { 100, 100 }, { 200, 100 }, { 200, 100 }, { 100, 50 } } },
        { L"canvas", L"<Canvas {NS}>{SHAPE}</Canvas>", { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } } },
    };

    for (const Case& c : cases)
    {
        for (int stretch = 0; stretch < 4; ++stretch)
        {
            const std::wstring shape = std::wstring(L"<Path x:Name='shape' Fill='Red' Data='M0,0 L100,0 L100,50 L0,50 Z' Stretch='") + c_stretchNames[stretch] +
                L"' HorizontalAlignment='Left' VerticalAlignment='Top'/>";
            Scene scene(Replace(c.container, L"{SHAPE}", shape));
            VerifySize(std::wstring(c_stretchNames[stretch]) + L" Path in " + c.name, scene.ActualSizeOf(L"shape"), c.expected[stretch]);
        }
    }
}

void ShapeLayoutCoverageIntegrationTests::VerifyUniformToFillShapesWithoutSizeAreHitInCanvas()
{
    TestCleanupWrapper cleanup;

    // The geometry is 40x24. Without a size it is drawn with that size at the origin of the shape, whatever the stretch.
    struct Case
    {
        const wchar_t* name;
        const wchar_t* attributes;
        bool isHitInside;       // at (20, 12)
        bool isHitNearCorner;   // at (38, 22)
        bool isHitBelowSize;    // at (15, 17): inside the stretched geometry of the 30x16 shapes, but below their height
    };
    const Case cases[] = {
        { L"Fill", L"Stretch='Fill'", true, true, true },
        { L"UniformToFill", L"Stretch='UniformToFill'", true, true, true },
        { L"UniformToFillWithSize", L"Stretch='UniformToFill' Width='30' Height='16'", true, false, false },
        { L"UniformToFillWithWidth", L"Stretch='UniformToFill' Width='30'", false, false, false },
    };
    const wchar_t* const shapes[][2] = { { L"Path", L"Data='M5,5 L45,5 L45,29 L5,29 Z'" }, { L"Polygon", L"Points='5,5 45,5 45,29 5,29'" } };

    std::wstring markup = L"<Canvas {NS} Width='800' Height='600'>";
    for (int shape = 0; shape < 2; ++shape)
    {
        for (int i = 0; i < 4; ++i)
        {
            markup += std::wstring(L"<") + shapes[shape][0] + L" x:Name='" + shapes[shape][0] + cases[i].name + L"' Fill='Red' " + shapes[shape][1] + L" " + cases[i].attributes +
                L" Canvas.Left='" + std::to_wstring(shape * 200) + L"' Canvas.Top='" + std::to_wstring(i * 100) + L"'/>";
        }
    }
    markup += L"</Canvas>";
    Scene scene(markup);

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& shape : shapes)
        {
            for (const Case& c : cases)
            {
                const std::wstring name = std::wstring(shape[0]) + c.name;
                auto element = scene.Find<FrameworkElement>(name.c_str());
                checker.Expect(IsPointHit(scene.Root(), element, 20, 12), c.isHitInside, name + L" inside");
                checker.Expect(IsPointHit(scene.Root(), element, 38, 22), c.isHitNearCorner, name + L" near the corner");
                checker.Expect(IsPointHit(scene.Root(), element, 15, 17), c.isHitBelowSize, name + L" below the size");
                checker.Expect(IsPointHit(scene.Root(), element, 43, 12), false, name + L" right of the geometry");
                checker.Expect(IsPointHit(scene.Root(), element, 20, 27), false, name + L" below the geometry");
            }
        }
    });
    checker.Verify(40);
}

void ShapeLayoutCoverageIntegrationTests::VerifyPathStretchTransformWhenStrokeThicknessReachesTheSize()
{
    TestCleanupWrapper cleanup;

    // The geometry 'M10,20 L30,30' has the bounds {10, 20, 20, 10}. A stroke as thick as the explicit size or thicker leaves no
    // room for the geometry, and the target is then a square of the stroke thickness (or the stroke thickness in just the
    // dimension that is too small), inset by half the thickness.
    struct Case
    {
        const wchar_t* stretch;
        double width;
        double height;
        double m11, m22, dx, dy;
    };
    const Case cases[] = {
        // Target {10, 10, 20, 20}.
        { L"Fill", 10, 10, 1, 2, 0, -30 },
        { L"Uniform", 10, 10, 1, 1, 0, -5 },
        { L"UniformToFill", 10, 10, 2, 2, -10, -30 },
        // Exactly as thick as the size: the same target.
        { L"Fill", 20, 20, 1, 2, 0, -30 },
        { L"Uniform", 20, 20, 1, 1, 0, -5 },
        { L"UniformToFill", 20, 20, 2, 2, -10, -30 },
        // Only the height is too small: target {10, 10, 80, 20}.
        { L"Fill", 100, 10, 4, 2, -30, -30 },
        { L"Uniform", 100, 10, 2, 2, 10, -30 },
        { L"UniformToFill", 100, 10, 4, 4, -30, -70 },
        // Only the width is too small: target {10, 10, 20, 80}.
        { L"Fill", 10, 100, 1, 8, 0, -150 },
        { L"Uniform", 10, 100, 1, 1, 0, 25 },
        { L"UniformToFill", 10, 100, 8, 8, -70, -150 },
        // Both are too small by different amounts: target {10, 10, 10, 20}.
        { L"Fill", 30, 12, 0.5, 2, 5, -30 },
        { L"Uniform", 30, 12, 0.5, 0.5, 5, 7.5 },
        { L"UniformToFill", 30, 12, 2, 2, -10, -30 },
    };

    struct Result
    {
        Matrix matrix;
        bool isMatrixTransform;
    };
    std::vector<Result> results;
    std::vector<Result> unsized;
    const double unsizedThickness[] = { 0, 4 };
    RunOnUIThread([&]()
    {
        for (const Case& c : cases)
        {
            auto path = safe_cast<Path^>(XamlReader::Load(ref new Platform::String((std::wstring(L"<Path ") + c_ns + L" Data='M10,20 L30,30' Stroke='Red' Stretch='" + c.stretch + L"'/>").c_str())));
            path->Width = c.width;
            path->Height = c.height;
            path->StrokeThickness = 20;
            auto transform = dynamic_cast<MatrixTransform^>(path->GeometryTransform);
            results.push_back({ transform != nullptr ? transform->Matrix : Matrix(), transform != nullptr });
        }

        // Without any size, the target is the geometry's own bounds at the offset of half the stroke thickness.
        for (double thickness : unsizedThickness)
        {
            for (const wchar_t* stretch : { L"Fill", L"Uniform", L"UniformToFill" })
            {
                auto path = safe_cast<Path^>(XamlReader::Load(ref new Platform::String((std::wstring(L"<Path ") + c_ns + L" Data='M10,20 L30,30' Stroke='Red' Stretch='" + stretch + L"'/>").c_str())));
                path->StrokeThickness = thickness;
                auto transform = dynamic_cast<MatrixTransform^>(path->GeometryTransform);
                unsized.push_back({ transform != nullptr ? transform->Matrix : Matrix(), transform != nullptr });
            }
        }
    });

    auto verifyMatrix = [](const std::wstring& what, const Result& result, double m11, double m22, double dx, double dy)
    {
        LOG_OUTPUT(L"%s: {%g, %g, %g, %g, %g, %g}, expected {%g, 0, 0, %g, %g, %g}", what.c_str(), result.matrix.M11, result.matrix.M12, result.matrix.M21, result.matrix.M22,
            result.matrix.OffsetX, result.matrix.OffsetY, m11, m22, dx, dy);
        VERIFY_IS_TRUE(result.isMatrixTransform);
        const double tolerance = 0.001;
        VERIFY_IS_TRUE(std::fabs(result.matrix.M11 - m11) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(result.matrix.M12) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(result.matrix.M21) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(result.matrix.M22 - m22) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(result.matrix.OffsetX - dx) <= tolerance);
        VERIFY_IS_TRUE(std::fabs(result.matrix.OffsetY - dy) <= tolerance);
    };

    VERIFY_ARE_EQUAL(ARRAYSIZE(cases), results.size());
    for (size_t i = 0; i < ARRAYSIZE(cases); ++i)
    {
        const Case& c = cases[i];
        verifyMatrix(std::wstring(c.stretch) + L" " + std::to_wstring(static_cast<int>(c.width)) + L"x" + std::to_wstring(static_cast<int>(c.height)) + L", stroke 20",
            results[i], c.m11, c.m22, c.dx, c.dy);
    }

    // The scale is 1 for every stretch mode, the geometry moves by its offset from the stroke inset.
    VERIFY_ARE_EQUAL(static_cast<size_t>(6), unsized.size());
    for (size_t i = 0; i < unsized.size(); ++i)
    {
        const double inset = unsizedThickness[i / 3] / 2;
        verifyMatrix(L"Unsized path " + std::to_wstring(i), unsized[i], 1, 1, inset - 10, inset - 20);
    }
}

void ShapeLayoutCoverageIntegrationTests::VerifyRectangleNegativeRadiusAndWidePenHitTest()
{
    TestCleanupWrapper cleanup;

    Scene scene(
        L"<Canvas {NS} Width='800' Height='600'>"
        L"  <Rectangle x:Name='bothNegative' Fill='Red' Width='100' Height='60' RadiusX='-20' RadiusY='-20' Canvas.Left='0' Canvas.Top='0'/>"
        L"  <Rectangle x:Name='negativeX' Fill='Red' Width='100' Height='60' RadiusX='-20' RadiusY='20' Canvas.Left='200' Canvas.Top='0'/>"
        L"  <Rectangle x:Name='negativeY' Fill='Red' Width='100' Height='60' RadiusX='20' RadiusY='-20' Canvas.Left='400' Canvas.Top='0'/>"
        L"  <Rectangle x:Name='positive' Fill='Red' Width='100' Height='60' RadiusX='20' RadiusY='20' Canvas.Left='600' Canvas.Top='0'/>"
        L"  <Rectangle x:Name='widePen' Stroke='Red' StrokeThickness='60' Width='40' Height='20' Canvas.Left='100' Canvas.Top='200'/>"
        L"  <Rectangle x:Name='longDashes' Stroke='Red' StrokeThickness='6' StrokeDashArray='20 20' Width='20' Height='20' Canvas.Left='400' Canvas.Top='250'/>"
        L"</Canvas>");

    HitChecker checker;
    RunOnUIThread([&]()
    {
        auto hit = [&](const wchar_t* name, float x, float y)
        {
            return IsPointHit(scene.Root(), scene.Find<FrameworkElement>(name), x, y);
        };

        // Corners with both radii negative are square.
        for (const wchar_t* name : { L"bothNegative" })
        {
            checker.Expect(hit(name, 1, 1), true, DescribePoint(L"both negative, top left corner", 1, 1));
            checker.Expect(hit(name, 99, 1), true, DescribePoint(L"both negative, top right corner", 99, 1));
            checker.Expect(hit(name, 1, 59), true, DescribePoint(L"both negative, bottom left corner", 1, 59));
            checker.Expect(hit(name, 99, 59), true, DescribePoint(L"both negative, bottom right corner", 99, 59));
            checker.Expect(hit(name, 50, 30), true, DescribePoint(L"both negative, center", 50, 30));
            checker.Expect(hit(name, 105, 30), false, DescribePoint(L"both negative, outside", 105, 30));
        }

        // The corners of the positive 20x20 radius are quarter circles around (20, 20), (80, 20), (20, 40) and (80, 40).
        const struct { float x; float y; bool hit; } corners[] = {
            { 1, 1, false }, { 99, 1, false }, { 1, 59, false }, { 99, 59, false }, { 1, 10, false }, { 10, 1, false },
            { 10, 10, true }, { 90, 10, true }, { 10, 50, true }, { 90, 50, true }, { 30, 1, true }, { 50, 30, true }, { 105, 30, false },
        };
        for (const auto& corner : corners)
        {
            checker.Expect(hit(L"positive", corner.x, corner.y), corner.hit, DescribePoint(L"positive radius", corner.x, corner.y));
        }

        // A negative radius next to a positive one acts as its absolute value: the same hit area as the positive radii.
        for (const wchar_t* name : { L"negativeX", L"negativeY" })
        {
            for (float y : { 1.0f, 5.0f, 10.0f, 20.0f, 30.0f, 40.0f, 50.0f, 59.0f })
            {
                for (float x : { 1.0f, 5.0f, 10.0f, 20.0f, 30.0f, 50.0f, 70.0f, 80.0f, 90.0f, 95.0f, 99.0f })
                {
                    checker.Expect(hit(name, x, y), hit(L"positive", x, y), DescribePoint(name, x, y));
                }
            }
        }

        // A pen of 60 around a 40x20 rectangle reaches 30 beyond each side (and out to the corner, with the miter join).
        const struct { float x; float y; bool hit; } pen[] = {
            { 20, 10, true }, { -28, 10, true }, { -32, 10, false }, { 68, 10, true }, { 72, 10, false },
            { 20, -28, true }, { 20, -32, false }, { 20, 48, true }, { 20, 52, false }, { -25, -25, true }, { 65, 45, true },
        };
        for (const auto& point : pen)
        {
            checker.Expect(hit(L"widePen", point.x, point.y), point.hit, DescribePoint(L"wide pen", point.x, point.y));
        }

        // Dashes much longer than the rectangle stroke its whole outline: the pen runs along the border at 3 from the sides.
        const struct { float x; float y; bool hit; } dashed[] = {
            { 10, 3, true }, { 3, 10, true }, { 17, 10, true }, { 10, 17, true }, { 10, 10, false }, { 10, -5, false }, { 25, 10, false },
        };
        for (const auto& point : dashed)
        {
            checker.Expect(hit(L"longDashes", point.x, point.y), point.hit, DescribePoint(L"long dashes", point.x, point.y));
        }
    });
    checker.Verify(150);
}

void ShapeLayoutCoverageIntegrationTests::VerifyPathWithoutDataHasNoHitAreaUntilDataIsSet()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    Scene scene(L"<Canvas {NS} Width='800' Height='600'><Path x:Name='path' Fill='Red' Stroke='Blue' StrokeThickness='10' Width='50' Height='50' Canvas.Left='100' Canvas.Top='100'/></Canvas>");

    const float xs[] = { -5, 5, 25, 45, 55 };
    HitChecker withoutData;
    wf::Size size;
    RunOnUIThread([&]()
    {
        auto path = scene.Find<Path>(L"path");
        size = wf::Size(static_cast<float>(path->ActualWidth), static_cast<float>(path->ActualHeight));
        for (float y : xs)
        {
            for (float x : xs)
            {
                withoutData.Expect(IsPointHit(scene.Root(), path, x, y), false, DescribePoint(L"without data", x, y));
            }
        }
    });
    VERIFY_ARE_EQUAL(50.0f, size.Width);
    VERIFY_ARE_EQUAL(50.0f, size.Height);
    withoutData.Verify(25);

    RunOnUIThread([&]()
    {
        auto geometry = ref new RectangleGeometry();
        geometry->Rect = wf::Rect(0, 0, 50, 50);
        scene.Find<Path>(L"path")->Data = geometry;
    });
    wh->WaitForIdle();

    HitChecker withData;
    RunOnUIThread([&]()
    {
        auto path = scene.Find<Path>(L"path");
        withData.Expect(IsPointHit(scene.Root(), path, 25, 25), true, L"with data, center");
        withData.Expect(IsPointHit(scene.Root(), path, 10, 40), true, L"with data, inside");
        withData.Expect(IsPointHit(scene.Root(), path, 100, 25), false, L"with data, far outside");
    });
    withData.Verify(3);

    RunOnUIThread([&]()
    {
        scene.Find<Path>(L"path")->Data = nullptr;
    });
    wh->WaitForIdle();

    HitChecker clearedData;
    RunOnUIThread([&]()
    {
        auto path = scene.Find<Path>(L"path");
        for (float y : xs)
        {
            for (float x : xs)
            {
                clearedData.Expect(IsPointHit(scene.Root(), path, x, y), false, DescribePoint(L"cleared data", x, y));
            }
        }
    });
    clearedData.Verify(25);
}

void ShapeLayoutCoverageIntegrationTests::VerifyShapeFillImageBrushVirtualSurfaceReportsVisibleBounds()
{
    TestCleanupWrapper cleanup;

    // One rectangle is painted with the first source by its fill, the other, on top, with the second by its stroke. Both
    // rectangles have the size of the canvas, and both sources are expected to be told the same visible region.
    VerifyVirtualSurfaceImageSourcesReportVisibleBounds(2, [](Canvas^ content, const std::vector<ImageBrush^>& brushes)
    {
        auto filled = ref new xaml_shapes::Rectangle();
        filled->Width = content->Width;
        filled->Height = content->Height;
        filled->Fill = brushes[0];
        auto stroked = ref new xaml_shapes::Rectangle();
        stroked->Width = content->Width;
        stroked->Height = content->Height;
        stroked->StrokeThickness = 20;
        stroked->Stroke = brushes[1];
        content->Children->Append(filled);
        content->Children->Append(stroked);
    });
}

void ShapeLayoutCoverageIntegrationTests::VerifyRectangleGeometryTransformsMoveTheStrokeAndFillHitTestAreas()
{
    TestCleanupWrapper cleanup;

    // The stroke of a Path whose RectangleGeometry has a Transform is drawn around the transformed rectangle with the
    // pen width unchanged by the transform. A transform that collapses the rectangle to a line leaves no area to hit.
    Scene scene(L"<Canvas {NS} Width='800' Height='600'>"
        L"<Path x:Name='translated' Stroke='Blue' StrokeThickness='4'><Path.Data><RectangleGeometry Rect='0,0,50,30'>"
        L"<RectangleGeometry.Transform><TranslateTransform X='20' Y='10'/></RectangleGeometry.Transform></RectangleGeometry></Path.Data></Path>"
        L"<Path x:Name='scaled' Stroke='Blue' StrokeThickness='4' Canvas.Top='100'><Path.Data><RectangleGeometry Rect='0,0,50,30'>"
        L"<RectangleGeometry.Transform><ScaleTransform ScaleX='2' ScaleY='1'/></RectangleGeometry.Transform></RectangleGeometry></Path.Data></Path>"
        L"<Path x:Name='collapsed' Fill='Red' Canvas.Top='200'><Path.Data><RectangleGeometry Rect='10,10,20,20'>"
        L"<RectangleGeometry.Transform><MatrixTransform Matrix='1,1,1,1,0,0'/></RectangleGeometry.Transform></RectangleGeometry></Path.Data></Path>"
        L"<Path x:Name='plain' Fill='Red' Canvas.Top='300'><Path.Data><RectangleGeometry Rect='10,10,20,20'/></Path.Data></Path>"
        L"</Canvas>");

    HitChecker checker;
    RunOnUIThread([&]()
    {
        auto translated = scene.Find<UIElement>(L"translated");
        auto scaled = scene.Find<UIElement>(L"scaled");
        auto collapsed = scene.Find<UIElement>(L"collapsed");
        auto plain = scene.Find<UIElement>(L"plain");
        auto expect = [&](UIElement^ shape, float x, float y, bool expected, const wchar_t* what)
        {
            checker.Expect(IsPointHit(scene.Root(), shape, x, y), expected, DescribePoint(what, x, y));
        };

        // The translated rectangle is [20, 70] x [10, 40]; the stroke reaches 2 beyond and inside its edges.
        expect(translated, 18.5f, 25, true, L"translated, outside the left edge");
        expect(translated, 21.5f, 25, true, L"translated, inside the left edge");
        expect(translated, 68.5f, 25, true, L"translated, inside the right edge");
        expect(translated, 45, 8.5f, true, L"translated, outside the top edge");
        expect(translated, 45, 11.5f, true, L"translated, inside the top edge");
        expect(translated, 45, 25, false, L"translated, in the middle (no fill)");
        expect(translated, 1.5f, 25, false, L"translated, at the edge before the translation");
        expect(translated, 72.5f, 25, false, L"translated, beyond the stroke at the right edge");
        expect(translated, 45, 6, false, L"translated, beyond the stroke at the top edge");

        // The scaled rectangle is [0, 100] x [0, 30]; the pen stays 4 wide.
        expect(scaled, 101.5f, 15, true, L"scaled, outside the right edge");
        expect(scaled, 98.5f, 15, true, L"scaled, inside the right edge");
        expect(scaled, 103, 15, false, L"scaled, beyond the stroke at the right edge");
        expect(scaled, 95, 15, false, L"scaled, in the middle (no fill)");
        expect(scaled, 50, 1.5f, true, L"scaled, inside the top edge");
        expect(scaled, 50, 33, false, L"scaled, beyond the stroke at the bottom edge");

        // The plain rectangle [10, 30] x [10, 30] is filled; the same rectangle collapsed onto a diagonal line has no area.
        expect(plain, 20, 20, true, L"plain, filled");
        for (float x : { 25.0f, 40.0f, 55.0f })
        {
            expect(collapsed, x, x, false, L"collapsed, on the line it collapsed to");
            expect(collapsed, x - 5, x + 5, false, L"collapsed, next to the line it collapsed to");
        }
    });
    checker.Verify(22);
}

void ShapeLayoutCoverageIntegrationTests::VerifyRectangleMinimumSizesDecideTheLayoutSizeWhenUnbounded()
{
    TestCleanupWrapper cleanup;

    // A Canvas measures its children with no bound at all. A Rectangle without an explicit size asks for nothing then, so
    // its minimum size is its size.
    {
        Scene scene(L"<Canvas {NS} Width='800' Height='600'>"
            L"<Rectangle x:Name='shape' Fill='Red' Stretch='UniformToFill' MinWidth='30' MinHeight='20'/>"
            L"</Canvas>");
        VerifySize(L"UniformToFill with a minimum size in a canvas", scene.ActualSizeOf(L"shape"), { 30, 20 });
    }

    // A ScrollViewer that scrolls both ways measures its content without a bound in either direction. A UniformToFill
    // Rectangle without an explicit size has nothing to fill then and asks for no more than its minimum size.
    {
        Scene scene(L"<Canvas {NS} Width='800' Height='600'>"
            L"<ScrollViewer Width='200' Height='200' HorizontalScrollBarVisibility='Auto' VerticalScrollBarVisibility='Auto' HorizontalScrollMode='Enabled' VerticalScrollMode='Enabled'>"
            L"<Rectangle x:Name='shape' Fill='Red' Stretch='UniformToFill' MinWidth='10' MinHeight='10'/>"
            L"</ScrollViewer>"
            L"</Canvas>");
        wf::Size desired;
        RunOnUIThread([&]() { desired = scene.Find<UIElement>(L"shape")->DesiredSize; });
        VerifySize(L"UniformToFill with a minimum size in a ScrollViewer scrolling both ways (desired size)", desired, { 10, 10 });
    }

    // MinHeight (MinWidth) also bounds the layout height (width) from below, so an infinite minimum gives an infinite layout
    // size in that dimension while the other dimension keeps its explicit size. Current behavior: an outline of infinite
    // extent is treated as empty (CShape::GetOutlineRect resets an infinite size to 0), so its fill has no area to hit, while
    // a finite twin at the same place is hit.
    struct InfiniteCase
    {
        const wchar_t* sizes;
        bool infiniteHeight;
    };
    const InfiniteCase infiniteCases[] = {
        { L"Width='100' MinHeight='Infinity'", true },
        { L"Height='100' MinWidth='Infinity'", false },
    };
    for (const auto& infiniteCase : infiniteCases)
    {
        Scene scene(std::wstring(L"<Canvas {NS} Width='800' Height='600'>")
            + L"<Rectangle x:Name='twin' Fill='Red' Width='100' Height='100'/>"
            + L"<Rectangle x:Name='shape' Fill='Red' " + infiniteCase.sizes + L"/>"
            + L"</Canvas>");
        const wf::Size size = scene.ActualSizeOf(L"shape");
        LOG_OUTPUT(L"%s: actual %f x %f", infiniteCase.sizes, size.Width, size.Height);
        bool shapeHit = true;
        bool twinHit = false;
        RunOnUIThread([&]()
        {
            shapeHit = IsPointHit(scene.Root(), scene.Find<UIElement>(L"shape"), 50, 50);
            twinHit = IsPointHit(scene.Root(), scene.Find<UIElement>(L"twin"), 50, 50);
        });
        if (infiniteCase.infiniteHeight)
        {
            VERIFY_ARE_EQUAL(100.0f, size.Width);
            VERIFY_IS_TRUE(std::isinf(size.Height) && size.Height > 0);
        }
        else
        {
            VERIFY_ARE_EQUAL(100.0f, size.Height);
            VERIFY_IS_TRUE(std::isinf(size.Width) && size.Width > 0);
        }
        VERIFY_IS_FALSE(shapeHit, L"The fill of an infinite outline has no area to hit.");
        VERIFY_IS_TRUE(twinHit, L"The finite twin at the same place is hit.");
    }
}

void ShapeLayoutCoverageIntegrationTests::VerifyRectangleGeometryBoundsFollowRoundedCornersAndTransforms()
{
    TestCleanupWrapper cleanup;

    // The rectangle 0,0,60,40 with rounded corners of radius 10 is the rectangle 10,10,40,20 grown by 10 on every side, so its
    // bounds are those of the rotated inner rectangle grown by 10: x from -6.34 - 10 to 38.30 + 10, y from 13.66 - 10 to 50.98 + 10.
    // The plain rectangle rotated by 30 degrees has its corners at (0,0), (51.96,30), (-20,34.64) and (31.96,64.64).
    Scene scene(L"<Canvas {NS} Width='800' Height='600'>"
        L"<Path x:Name='rounded' Fill='Red'><Path.Data><RectangleGeometry Rect='0,0,60,40' RadiusX='10' RadiusY='10'/></Path.Data></Path>"
        L"<Path x:Name='roundedTranslated' Fill='Red'><Path.Data><RectangleGeometry Rect='0,0,60,40' RadiusX='10' RadiusY='10'>"
        L"<RectangleGeometry.Transform><TranslateTransform X='20' Y='10'/></RectangleGeometry.Transform></RectangleGeometry></Path.Data></Path>"
        L"<Path x:Name='roundedScaled' Fill='Red'><Path.Data><RectangleGeometry Rect='0,0,60,40' RadiusX='10' RadiusY='10'>"
        L"<RectangleGeometry.Transform><ScaleTransform ScaleX='2' ScaleY='1'/></RectangleGeometry.Transform></RectangleGeometry></Path.Data></Path>"
        L"<Path x:Name='roundedRotated' Fill='Red'><Path.Data><RectangleGeometry Rect='0,0,60,40' RadiusX='10' RadiusY='10'>"
        L"<RectangleGeometry.Transform><RotateTransform Angle='30'/></RectangleGeometry.Transform></RectangleGeometry></Path.Data></Path>"
        L"<Path x:Name='plainRotated' Fill='Red'><Path.Data><RectangleGeometry Rect='0,0,60,40'>"
        L"<RectangleGeometry.Transform><RotateTransform Angle='30'/></RectangleGeometry.Transform></RectangleGeometry></Path.Data></Path>"
        L"</Canvas>");

    struct Expected
    {
        const wchar_t* name;
        wf::Rect bounds;
    };
    const Expected expected[] = {
        { L"rounded", { 0, 0, 60, 40 } },
        { L"roundedTranslated", { 20, 10, 60, 40 } },
        { L"roundedScaled", { 0, 0, 120, 40 } },
        { L"roundedRotated", { -16.34f, 3.66f, 64.64f, 57.32f } },
        { L"plainRotated", { -20.0f, 0.0f, 71.96f, 64.64f } },
    };
    std::vector<wf::Rect> actual;
    RunOnUIThread([&]()
    {
        for (const Expected& e : expected)
        {
            actual.push_back(scene.Find<Path>(e.name)->Data->Bounds);
        }
    });
    VERIFY_ARE_EQUAL(ARRAYSIZE(expected), actual.size());
    for (size_t i = 0; i < actual.size(); ++i)
    {
        const wf::Rect& a = actual[i];
        const wf::Rect& e = expected[i].bounds;
        LOG_OUTPUT(L"%s: bounds (%.2f, %.2f, %.2f, %.2f), expected (%.2f, %.2f, %.2f, %.2f)", expected[i].name, a.X, a.Y, a.Width, a.Height, e.X, e.Y, e.Width, e.Height);
        VERIFY_IS_TRUE(std::fabs(a.X - e.X) < 0.5f);
        VERIFY_IS_TRUE(std::fabs(a.Y - e.Y) < 0.5f);
        VERIFY_IS_TRUE(std::fabs(a.Width - e.Width) < 0.5f);
        VERIFY_IS_TRUE(std::fabs(a.Height - e.Height) < 0.5f);
    }
}

void ShapeLayoutCoverageIntegrationTests::VerifyPolylinesRenderedAsCompositionShapesHitTestByTheirLineJoin()
{
    TestCleanupWrapper cleanup;
    // Polylines are drawn as Composition shapes in this mode, with the line join of the shape; hit testing does not depend
    // on it and follows the join. (The Composition tree is a mock here, which no test API reads back.)
    WUCRenderingScopeGuard guard(DCompRendering::WUCShapesSynchronousCompTree);
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

    struct Case
    {
        const wchar_t* name;
        PenLineJoin join;
        bool hitsNearTheVertex;   // 2 beyond the vertex, within the pen radius of 5
        bool hitsFurtherOut;      // 10 beyond the vertex, beyond the pen radius
        xaml_shapes::Polyline^ shape;
    };
    std::vector<Case> cases = {
        { L"Miter", PenLineJoin::Miter, true, true, nullptr },
        { L"Bevel", PenLineJoin::Bevel, false, false, nullptr },
        { L"Round", PenLineJoin::Round, true, false, nullptr },
    };

    Canvas^ root = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            for (auto& c : cases) { c.shape = nullptr; }
            root = nullptr;
            wh->WindowContent = nullptr;
        });
    });
    RunOnUIThread([&]()
    {
        root = ref new Canvas();
        int row = 0;
        for (auto& c : cases)
        {
            c.shape = ref new xaml_shapes::Polyline();
            c.shape->StrokeThickness = 10;
            c.shape->Stroke = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);
            c.shape->StrokeLineJoin = c.join;
            auto points = ref new PointCollection();
            points->Append(wf::Point(20, 20));
            points->Append(wf::Point(220, 45));
            points->Append(wf::Point(20, 70));
            c.shape->Points = points;
            Canvas::SetTop(c.shape, 100.0 * row++);
            root->Children->Append(c.shape);
        }
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    // The vertex (220, 45) of a 14 degree corner: the outer offset points of the two legs are at x = 220.6, so a Bevel stops
    // there, a Round join reaches 5 beyond the vertex and a Miter join reaches 40 beyond it (within the miter limit of 10).
    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& c : cases)
        {
            checker.Expect(IsPointHit(root, c.shape, 150, 36.5f), true, DescribePoint((std::wstring(c.name) + L", on the first leg").c_str(), 150, 36.5));
            checker.Expect(IsPointHit(root, c.shape, 222, 45), c.hitsNearTheVertex, DescribePoint((std::wstring(c.name) + L", just beyond the vertex").c_str(), 222, 45));
            checker.Expect(IsPointHit(root, c.shape, 230, 45), c.hitsFurtherOut, DescribePoint((std::wstring(c.name) + L", further beyond the vertex").c_str(), 230, 45));
            checker.Expect(IsPointHit(root, c.shape, 150, 45), false, DescribePoint((std::wstring(c.name) + L", between the legs").c_str(), 150, 45));
        }
    });
    checker.Verify(12);
}

} } } } } }
