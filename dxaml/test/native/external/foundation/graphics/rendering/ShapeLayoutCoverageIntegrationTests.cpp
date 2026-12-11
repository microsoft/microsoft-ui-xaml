// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ShapeLayoutCoverageIntegrationTests.h"
#include "../HitTestCoverageHelpers.h"
#include "../CoverageScenarioSharedHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <GuardedUIThreadHelpers.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <algorithm>
#include <cmath>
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

} } } } } }
