// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GeometryCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <cmath>
#include <collection.h>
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

    void VerifyRect(const wf::Rect& actual, float x, float y, float width, float height, float tolerance = 0.01f)
    {
        LOG_OUTPUT(L"Expected {%f, %f, %f, %f}, actual {%f, %f, %f, %f}", x, y, width, height, actual.X, actual.Y, actual.Width, actual.Height);
        VERIFY_IS_TRUE(IsClose(x, actual.X, tolerance) && IsClose(y, actual.Y, tolerance)
            && IsClose(width, actual.Width, tolerance) && IsClose(height, actual.Height, tolerance));
    }

    void VerifyPoint(const wf::Point& actual, float x, float y, float tolerance = 0.01f)
    {
        LOG_OUTPUT(L"Expected (%f, %f), actual (%f, %f)", x, y, actual.X, actual.Y);
        VERIFY_IS_TRUE(IsClose(x, actual.X, tolerance) && IsClose(y, actual.Y, tolerance));
    }

    bool LoadFails(Platform::String^ markup)
    {
        try
        {
            xaml_markup::XamlReader::Load(markup);
        }
        catch (Platform::Exception^ e)
        {
            LOG_OUTPUT(L"XamlReader.Load failed as expected with 0x%08X", e->HResult);
            return true;
        }
        return false;
    }

    Platform::String^ MakePathMarkup(const wchar_t* data)
    {
        return L"<Path xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Data='" + ref new Platform::String(data) + L"'/>";
    }

    // Returns false (instead of throwing out of the UI callback) when the path data doesn't load.
    bool TryParsePathData(const wchar_t* data, Geometry^& geometry)
    {
        LOG_OUTPUT(L"Parsing path data \"%s\"", data);
        geometry = nullptr;
        try
        {
            auto path = dynamic_cast<xaml_shapes::Path^>(xaml_markup::XamlReader::Load(MakePathMarkup(data)));
            geometry = path ? path->Data : nullptr;
        }
        catch (Platform::Exception^ e)
        {
            LOG_OUTPUT(L"XamlReader.Load failed with 0x%08X", e->HResult);
        }
        return geometry != nullptr;
    }

    void VerifyPathDataBounds(const wchar_t* data, float x, float y, float width, float height)
    {
        Geometry^ geometry = nullptr;
        VERIFY_IS_TRUE(TryParsePathData(data, geometry));
        VerifyRect(geometry->Bounds, x, y, width, height);
    }

    PathGeometry^ ParsePathGeometry(const wchar_t* data, unsigned int expectedFigureCount)
    {
        Geometry^ geometry = nullptr;
        VERIFY_IS_TRUE(TryParsePathData(data, geometry));
        auto pathGeometry = dynamic_cast<PathGeometry^>(geometry);
        VERIFY_IS_NOT_NULL(pathGeometry);
        VERIFY_ARE_EQUAL(expectedFigureCount, pathGeometry->Figures->Size);
        return pathGeometry;
    }

    void VerifyInvalidPathData(const wchar_t* data)
    {
        LOG_OUTPUT(L"Parsing invalid path data \"%s\"", data);
        VERIFY_IS_TRUE(LoadFails(MakePathMarkup(data)));
    }

    PathGeometry^ MakeFigureGeometry(wf::Point start, std::initializer_list<PathSegment^> segments)
    {
        auto figure = ref new PathFigure();
        figure->StartPoint = start;
        if (!figure->Segments)
        {
            figure->Segments = ref new PathSegmentCollection();
        }
        for (PathSegment^ segment : segments)
        {
            figure->Segments->Append(segment);
        }

        auto geometry = ref new PathGeometry();
        if (!geometry->Figures)
        {
            geometry->Figures = ref new PathFigureCollection();
        }
        geometry->Figures->Append(figure);
        return geometry;
    }

    ArcSegment^ MakeArc(float x, float y, float radius)
    {
        auto arc = ref new ArcSegment();
        arc->Point = wf::Point(x, y);
        arc->Size = wf::Size(radius, radius);
        arc->SweepDirection = SweepDirection::Clockwise;
        return arc;
    }

    // Verifies that the bounds follow a translating and a 90 degree rotating Geometry.Transform, and returns the
    // untransformed bounds.
    wf::Rect VerifyBoundsFollowTransform(Geometry^ geometry)
    {
        geometry->Transform = nullptr;
        const wf::Rect natural = geometry->Bounds;

        auto translate = ref new TranslateTransform();
        translate->X = 100;
        translate->Y = 50;
        geometry->Transform = translate;
        VerifyRect(geometry->Bounds, natural.X + 100, natural.Y + 50, natural.Width, natural.Height);

        // Rotating by 90 degrees maps (x, y) to (-y, x).
        auto rotate = ref new RotateTransform();
        rotate->Angle = 90;
        geometry->Transform = rotate;
        VerifyRect(geometry->Bounds, -(natural.Y + natural.Height), natural.X, natural.Height, natural.Width, 0.05f);

        geometry->Transform = nullptr;
        VerifyRect(geometry->Bounds, natural.X, natural.Y, natural.Width, natural.Height);
        return natural;
    }

    void VerifyStretchMatrix(xaml_shapes::Path^ path, Stretch stretch, double width, double height, double strokeThickness,
        double m11, double m22, double offsetX, double offsetY)
    {
        path->Stretch = stretch;
        path->Width = width;
        path->Height = height;
        path->StrokeThickness = strokeThickness;

        auto transform = dynamic_cast<MatrixTransform^>(path->GeometryTransform);
        VERIFY_IS_NOT_NULL(transform);
        const Matrix matrix = transform->Matrix;
        LOG_OUTPUT(L"Stretch %d, %fx%f, StrokeThickness %f: expected {%f, 0, 0, %f, %f, %f}, actual {%f, %f, %f, %f, %f, %f}",
            static_cast<int>(stretch), width, height, strokeThickness, m11, m22, offsetX, offsetY,
            matrix.M11, matrix.M12, matrix.M21, matrix.M22, matrix.OffsetX, matrix.OffsetY);
        const double tolerance = 0.001;
        VERIFY_IS_TRUE(std::abs(matrix.M11 - m11) <= tolerance && std::abs(matrix.M12) <= tolerance
            && std::abs(matrix.M21) <= tolerance && std::abs(matrix.M22 - m22) <= tolerance
            && std::abs(matrix.OffsetX - offsetX) <= tolerance && std::abs(matrix.OffsetY - offsetY) <= tolerance);
    }

    bool IsPointHit(UIElement^ subtree, UIElement^ element, float x, float y)
    {
        const wf::Point hostPoint = element->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y));
        return ContainsElement(VisualTreeHelper::FindElementsInHostCoordinates(hostPoint, subtree), element);
    }

    bool IsRectHit(UIElement^ subtree, UIElement^ element, float x, float y, float size)
    {
        const wf::Point hostPoint = element->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y));
        return ContainsElement(VisualTreeHelper::FindElementsInHostCoordinates(wf::Rect(hostPoint.X, hostPoint.Y, size, size), subtree), element);
    }

    void VerifyFinite(const wf::Point& point)
    {
        LOG_OUTPUT(L"Point (%f, %f)", point.X, point.Y);
        VERIFY_IS_TRUE(std::isfinite(point.X) && std::isfinite(point.Y));
    }
}

bool GeometryCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool GeometryCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool GeometryCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void GeometryCoverageIntegrationTests::VerifyPathDataMiniLanguageBoundsAndParseErrors()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        // Geometry.Bounds of curves are tight: the quadratic (0,0) (10,-20) (20,0) peaks at y = -10.
        VerifyPathDataBounds(L"M0,0 Q10,-20 20,0", 0, -10, 20, 10);

        // T reflects the previous Q control point around the current point, both absolute and relative.
        VerifyPathDataBounds(L"M0,0 Q10,-20 20,0 T40,0", 0, -10, 40, 20);
        VerifyPathDataBounds(L"M0,0 Q10,-20 20,0 t20,0", 0, -10, 40, 20);
        {
            PathGeometry^ geometry = ParsePathGeometry(L"M0,0 Q10,-20 20,0 T40,0", 1);
            auto segments = geometry->Figures->GetAt(0)->Segments;
            VERIFY_ARE_EQUAL(2u, segments->Size);
            auto smooth = dynamic_cast<QuadraticBezierSegment^>(segments->GetAt(1));
            VERIFY_IS_NOT_NULL(smooth);
            VerifyPoint(smooth->Point1, 30, 20);
            VerifyPoint(smooth->Point2, 40, 0);
        }

        // After a line there is nothing to reflect: the control point is the current point.
        VerifyPathDataBounds(L"M0,0 L20,0 T40,0", 0, 0, 40, 0);

        // S reflects the second control point of the previous C, both absolute and relative.
        VerifyPathDataBounds(L"M0,0 C0,-20 20,-20 20,0 S40,20 40,0", 0, -15, 40, 30);
        VerifyPathDataBounds(L"M0,0 C0,-20 20,-20 20,0 s20,20 20,0", 0, -15, 40, 30);

        // After a line the first control point of S is the current point; the curve peaks at t = 2/3, y = 80/9.
        VerifyPathDataBounds(L"M0,0 L20,0 S40,20 40,0", 0, 0, 40, 80.0f / 9.0f);
        {
            PathGeometry^ geometry = ParsePathGeometry(L"M0,0 L20,0 S40,20 40,0", 1);
            auto smooth = dynamic_cast<BezierSegment^>(geometry->Figures->GetAt(0)->Segments->GetAt(1));
            VERIFY_IS_NOT_NULL(smooth);
            VerifyPoint(smooth->Point1, 20, 0);
            VerifyPoint(smooth->Point2, 40, 20);
            VerifyPoint(smooth->Point3, 40, 0);
        }

        // The same holds for relative s and t after a line: the first control point is the current point (20,0).
        {
            auto smooth = dynamic_cast<BezierSegment^>(ParsePathGeometry(L"M0,0 L20,0 s20,20 20,0", 1)->Figures->GetAt(0)->Segments->GetAt(1));
            VERIFY_IS_NOT_NULL(smooth);
            VerifyPoint(smooth->Point1, 20, 0);
            VerifyPoint(smooth->Point2, 40, 20);
            VerifyPoint(smooth->Point3, 40, 0);

            auto smoothQuadratic = dynamic_cast<QuadraticBezierSegment^>(ParsePathGeometry(L"M0,0 L20,0 t20,0", 1)->Figures->GetAt(0)->Segments->GetAt(1));
            VERIFY_IS_NOT_NULL(smoothQuadratic);
            VerifyPoint(smoothQuadratic->Point1, 20, 0);
            VerifyPoint(smoothQuadratic->Point2, 40, 0);
        }

        // Reflection is around a current point with a non-zero y: (20,-10) around (20,10) is (20,30), and
        // (10,-10) around (20,10) is (30,30).
        {
            auto smooth = dynamic_cast<BezierSegment^>(ParsePathGeometry(L"M0,10 C0,-10 20,-10 20,10 S40,30 40,10", 1)->Figures->GetAt(0)->Segments->GetAt(1));
            VERIFY_IS_NOT_NULL(smooth);
            VerifyPoint(smooth->Point1, 20, 30);
            VerifyPoint(smooth->Point2, 40, 30);
            VerifyPoint(smooth->Point3, 40, 10);

            auto smoothQuadratic = dynamic_cast<QuadraticBezierSegment^>(ParsePathGeometry(L"M0,10 Q10,-10 20,10 T40,10", 1)->Figures->GetAt(0)->Segments->GetAt(1));
            VERIFY_IS_NOT_NULL(smoothQuadratic);
            VerifyPoint(smoothQuadratic->Point1, 30, 30);
            VerifyPoint(smoothQuadratic->Point2, 40, 10);
        }

        // A leading relative move is relative to the origin; a later one to the current point.
        VerifyPathDataBounds(L"m10,10 l10,0", 10, 10, 10, 0);
        VerifyPathDataBounds(L"M0,0 L5,5 m10,10 l1,0", 0, 0, 16, 15);

        // Extra coordinate pairs repeat the previous command (line-to after a move), with optional
        // separating commas and white space after a comma.
        VerifyPathDataBounds(L"M0,0 10,10 20,0", 0, 0, 20, 10);
        VerifyPathDataBounds(L"M0,0 L10,10,20,20", 0, 0, 20, 20);
        VerifyPathDataBounds(L"M0,0 L10, 10", 0, 0, 10, 10);

        // A drawing command after Z starts a new figure at the start point of the closed figure.
        VerifyPathDataBounds(L"M5,5 L15,5 L15,15 Z l20,20", 5, 5, 20, 20);
        {
            PathGeometry^ geometry = ParsePathGeometry(L"M5,5 L15,5 L15,15 Z l20,20", 2);
            VERIFY_IS_TRUE(geometry->Figures->GetAt(0)->IsClosed);
            PathFigure^ reopened = geometry->Figures->GetAt(1);
            VERIFY_IS_FALSE(reopened->IsClosed);
            VerifyPoint(reopened->StartPoint, 5, 5);
            VERIFY_ARE_EQUAL(1u, reopened->Segments->Size);
            auto line = dynamic_cast<LineSegment^>(reopened->Segments->GetAt(0));
            VERIFY_IS_NOT_NULL(line);
            VerifyPoint(line->Point, 25, 25);
        }
        VerifyPathDataBounds(L"M5,5 L15,5 Z q15,15 20,20", 5, 5, 20, 20);
        VerifyPathDataBounds(L"M5,5 L15,5 Z c5,5 15,15 20,20", 5, 5, 20, 20);
        {
            PathGeometry^ geometry = ParsePathGeometry(L"M5,5 L15,5 Z a5,5 0 0 1 10,0", 2);
            PathFigure^ reopened = geometry->Figures->GetAt(1);
            VerifyPoint(reopened->StartPoint, 5, 5);
            auto arc = dynamic_cast<ArcSegment^>(reopened->Segments->GetAt(0));
            VERIFY_IS_NOT_NULL(arc);
            VerifyPoint(arc->Point, 15, 5);
            VERIFY_ARE_EQUAL(5.0f, arc->Size.Width);
            VERIFY_ARE_EQUAL(5.0f, arc->Size.Height);
            VERIFY_IS_FALSE(arc->IsLargeArc);
            VERIFY_IS_TRUE(arc->SweepDirection == SweepDirection::Clockwise);

            // The half circle from (5,5) to (15,5) spans x 5..15 and has a height of its radius.
            const wf::Rect bounds = geometry->Bounds;
            VerifyRect(wf::Rect(bounds.X, 0, bounds.Width, bounds.Height), 5, 0, 10, 5, 0.05f);
        }

        // F is only allowed as the first token: F0 is EvenOdd and F1 is Nonzero.
        VERIFY_IS_TRUE(ParsePathGeometry(L"F1 M0,0 L10,10 L0,10 Z", 1)->FillRule == FillRule::Nonzero);
        VERIFY_IS_TRUE(ParsePathGeometry(L"F0 M0,0 L10,10 L0,10 Z", 1)->FillRule == FillRule::EvenOdd);

        // Drawing commands need a current figure.
        VerifyInvalidPathData(L"L10,10");
        VerifyInvalidPathData(L"H10");
        VerifyInvalidPathData(L"C1,1 2,2 3,3");
        VerifyInvalidPathData(L"Q1,1 2,2");
        VerifyInvalidPathData(L"A5,5 0 0 1 10,10");
        VerifyInvalidPathData(L"S10,10 20,20");
        VerifyInvalidPathData(L"T10,10");

        // Numbers without a command to repeat (at the start, after a comma, after Z).
        VerifyInvalidPathData(L"5,5");
        VerifyInvalidPathData(L",5");
        VerifyInvalidPathData(L"M0,0 L1,1 Z 5,5");

        // Misplaced or unknown commands, missing parameters and invalid flags.
        VerifyInvalidPathData(L"M0,0 F1");
        VerifyInvalidPathData(L"M0,0 X5");
        VerifyInvalidPathData(L"M0,0 L10");
        VerifyInvalidPathData(L"M0,0 L10,");
        VerifyInvalidPathData(L"M0,0 A10,10 0 2 0 20,20");
        VerifyInvalidPathData(L"F2 M0,0 L1,1");

        // The abstract Geometry type can't be created from markup.
        VERIFY_IS_TRUE(LoadFails(
            L"<Path xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Path.Data><Geometry/></Path.Data></Path>"));
    });
}

void GeometryCoverageIntegrationTests::VerifyTransformedGeometryBoundsForEverySegmentType()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([]()
    {
        LOG_OUTPUT(L"Arc segments");
        VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { MakeArc(20, 0, 10) }));

        // A zero-size arc is a straight line, and an arc that ends at its start point adds nothing.
        VerifyRect(VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { MakeArc(30, 40, 0) })), 0, 0, 30, 40);
        VerifyRect(VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(10, 10), { MakeArc(10, 10, 5) })), 10, 10, 0, 0);

        // A 60 degree arc of a radius 10 circle is a single curve; its bulge makes it 10 - 10 * cos(30) wide.
        {
            const wf::Rect natural = VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(8.660254f, -5), { MakeArc(8.660254f, 5, 10) }));
            VerifyRect(wf::Rect(0, natural.Y, natural.Width, natural.Height), 0, -5, 1.339746f, 10, 0.05f);
        }

        LOG_OUTPUT(L"Bezier followed by an arc that starts at the end of the Bezier");
        {
            auto bezier = ref new BezierSegment();
            bezier->Point1 = wf::Point(0, -20);
            bezier->Point2 = wf::Point(20, -20);
            bezier->Point3 = wf::Point(20, 0);
            const wf::Rect natural = VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { bezier, MakeArc(40, 0, 10) }));
            // The Bezier peaks at y = -15; the half circle from (20,0) to (40,0) ends the figure at x = 40.
            VerifyRect(wf::Rect(natural.X, natural.Y, natural.Width, 0), 0, -15, 40, 0);
        }

        LOG_OUTPUT(L"Quadratic Bezier and line segments");
        {
            auto quadratic = ref new QuadraticBezierSegment();
            quadratic->Point1 = wf::Point(10, -20);
            quadratic->Point2 = wf::Point(20, 0);
            VerifyRect(VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { quadratic })), 0, -10, 20, 10);

            // A quadratic followed by an arc that starts at the end of the quadratic.
            auto followed = ref new QuadraticBezierSegment();
            followed->Point1 = wf::Point(10, -20);
            followed->Point2 = wf::Point(20, 0);
            const wf::Rect natural = VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { followed, MakeArc(40, 0, 10) }));
            VerifyRect(wf::Rect(natural.X, 0, natural.Width, 0), 0, 0, 40, 0);

            // Asymmetric control points: the curve (0,0) (0,-20) (20,-40) (20,0) peaks at y = -40 / sqrt(3).
            auto asymmetric = ref new BezierSegment();
            asymmetric->Point1 = wf::Point(0, -20);
            asymmetric->Point2 = wf::Point(20, -40);
            asymmetric->Point3 = wf::Point(20, 0);
            VerifyRect(VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { asymmetric })), 0, -23.094011f, 20, 23.094011f, 0.05f);

            auto line = ref new LineSegment();
            line->Point = wf::Point(30, -40);
            VerifyRect(VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { line })), 0, -40, 30, 40);
        }

        // Poly segments are transformed in batches of 16 curves; the last curve of the longer segments is in a
        // second batch and determines the right and bottom edges.
        for (const bool secondBatch : { false, true })
        {
            LOG_OUTPUT(L"PolyBezierSegment and PolyQuadraticBezierSegment, second batch: %d", secondBatch);

            auto polyBezier = ref new PolyBezierSegment();
            auto polyQuadratic = ref new PolyQuadraticBezierSegment();
            if (!polyBezier->Points)
            {
                polyBezier->Points = ref new PointCollection();
            }
            if (!polyQuadratic->Points)
            {
                polyQuadratic->Points = ref new PointCollection();
            }
            for (int i = 0; i < 16; ++i)
            {
                const float x0 = i * 10.0f;
                polyBezier->Points->Append(wf::Point(x0 + 3, -5));
                polyBezier->Points->Append(wf::Point(x0 + 7, 5));
                polyBezier->Points->Append(wf::Point(x0 + 10, 0));
                polyQuadratic->Points->Append(wf::Point(x0 + 5, -8));
                polyQuadratic->Points->Append(wf::Point(x0 + 10, 0));
            }
            if (secondBatch)
            {
                polyBezier->Points->Append(wf::Point(200, 80));
                polyBezier->Points->Append(wf::Point(250, 100));
                polyBezier->Points->Append(wf::Point(300, 120));
                polyQuadratic->Points->Append(wf::Point(250, 110));
                polyQuadratic->Points->Append(wf::Point(300, 120));
            }
            VERIFY_ARE_EQUAL(secondBatch ? 51u : 48u, polyBezier->Points->Size);
            VERIFY_ARE_EQUAL(secondBatch ? 34u : 32u, polyQuadratic->Points->Size);

            const float right = secondBatch ? 300.0f : 160.0f;

            const wf::Rect bezierBounds = VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { polyBezier }));
            VerifyPoint(wf::Point(bezierBounds.X, bezierBounds.X + bezierBounds.Width), 0, right);
            if (secondBatch)
            {
                VerifyPoint(wf::Point(0, bezierBounds.Y + bezierBounds.Height), 0, 120);
            }

            // Each quadratic (x0,0) (x0+5,-8) (x0+10,0) peaks at y = -4.
            const wf::Rect quadraticBounds = VerifyBoundsFollowTransform(MakeFigureGeometry(wf::Point(0, 0), { polyQuadratic }));
            VerifyRect(quadraticBounds, 0, -4, right, secondBatch ? 124.0f : 4.0f);
        }

        LOG_OUTPUT(L"LineGeometry");
        auto line = ref new LineGeometry();
        line->StartPoint = wf::Point(0, 0);
        line->EndPoint = wf::Point(10, 20);
        VerifyRect(line->Bounds, 0, 0, 10, 20);

        line->Transform = ref new TranslateTransform();
        VerifyRect(line->Bounds, 0, 0, 10, 20);

        auto translate = ref new TranslateTransform();
        translate->X = 5;
        translate->Y = 5;
        line->Transform = translate;
        VerifyRect(line->Bounds, 5, 5, 10, 20);

        auto scale = ref new ScaleTransform();
        scale->ScaleX = 2;
        scale->ScaleY = 3;
        line->Transform = scale;
        VerifyRect(line->Bounds, 0, 0, 20, 60);

        auto rotate = ref new RotateTransform();
        rotate->Angle = 90;
        line->Transform = rotate;
        VerifyRect(line->Bounds, -20, 0, 20, 10, 0.05f);
    });
}

void GeometryCoverageIntegrationTests::VerifyShapeStretchTransformAndStrokeHitTesting()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    RunOnUIThread([]()
    {
        // Not in the tree: the explicit Width/Height is the stretch target, inset by the stroke thickness.
        // The natural bounds of the geometry are {10, 20, 20, 10}.
        auto path = dynamic_cast<xaml_shapes::Path^>(xaml_markup::XamlReader::Load(
            L"<Path xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Data='M10,20 L30,30' Stroke='Red'/>"));
        VERIFY_IS_NOT_NULL(path);

        VerifyStretchMatrix(path, Stretch::None, 100, 100, 0, 1, 1, 0, 0);

        // Target narrower than the geometry's aspect ratio (scale 5 vs 10).
        VerifyStretchMatrix(path, Stretch::Uniform, 100, 100, 0, 5, 5, -50, -75);
        VerifyStretchMatrix(path, Stretch::UniformToFill, 100, 100, 0, 10, 10, -100, -200);
        VerifyStretchMatrix(path, Stretch::Fill, 100, 100, 0, 5, 10, -50, -200);

        // Target wider than the geometry's aspect ratio (scale 10 vs 5).
        VerifyStretchMatrix(path, Stretch::Uniform, 200, 50, 0, 5, 5, 0, -100);
        VerifyStretchMatrix(path, Stretch::UniformToFill, 200, 50, 0, 10, 10, -100, -200);

        // Target with exactly the geometry's aspect ratio.
        VerifyStretchMatrix(path, Stretch::Uniform, 200, 100, 0, 10, 10, -100, -200);
        VerifyStretchMatrix(path, Stretch::UniformToFill, 200, 100, 0, 10, 10, -100, -200);

        // StrokeThickness 2 insets the target by 1 on each side.
        VerifyStretchMatrix(path, Stretch::Uniform, 100, 100, 2, 4.9, 4.9, -48, -72.5);
        VerifyStretchMatrix(path, Stretch::UniformToFill, 100, 100, 2, 9.8, 9.8, -97, -195);
        VerifyStretchMatrix(path, Stretch::Uniform, 200, 50, 2, 4.8, 4.8, 4, -95);
        VerifyStretchMatrix(path, Stretch::UniformToFill, 200, 50, 2, 9.9, 9.9, -98, -197);
        VerifyStretchMatrix(path, Stretch::None, 100, 100, 2, 1, 1, 0, 0);
    });

    Grid^ root = nullptr;
    xaml_shapes::Path^ stretched = nullptr;
    xaml_shapes::Path^ triangle = nullptr;

    RunOnUIThread([&]()
    {
        root = safe_cast<Grid^>(xaml_markup::XamlReader::Load(
            L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"      Width='300' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Path x:Name='stretched' Data='M0,0 L10,10' Stretch='Fill' Width='100' Height='50' Stroke='Red' StrokeThickness='4' "
            L"        HorizontalAlignment='Left' VerticalAlignment='Top'/>"
            L"  <Path x:Name='triangle' Data='M0,0 L100,0 L0,100 Z' Fill='Black' Stroke='Red' StrokeThickness='0' Width='100' Height='100' "
            L"        Margin='150,0,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'/>"
            L"</Grid>"));
        stretched = safe_cast<xaml_shapes::Path^>(root->FindName(L"stretched"));
        triangle = safe_cast<xaml_shapes::Path^>(root->FindName(L"triangle"));
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        // The stroke runs from (2,2) to (98,48) (the 100x50 box inset by half the thickness) and is 4 wide.
        VERIFY_IS_TRUE(IsPointHit(root, stretched, 50, 25));
        VERIFY_IS_TRUE(IsPointHit(root, stretched, 50, 26.5f));     // 1.35 from the center line
        VERIFY_IS_FALSE(IsPointHit(root, stretched, 50, 28.5f));    // 3.16 from the center line
        VERIFY_IS_FALSE(IsPointHit(root, stretched, 50, 50));       // on the unstretched diagonal
        VERIFY_IS_FALSE(IsPointHit(root, stretched, 80, 10));

        // A rectangle inside the triangle hits the fill; one outside it hits nothing while the stroke has no thickness.
        VERIFY_IS_TRUE(IsRectHit(root, triangle, 10, 10, 4));
        VERIFY_IS_FALSE(IsRectHit(root, triangle, 55, 55, 4));

        triangle->StrokeThickness = 20;
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        // The corner (55,55) is 7.1 from the hypotenuse, inside the half thickness of 10.
        VERIFY_IS_TRUE(IsRectHit(root, triangle, 55, 55, 4));

        stretched = nullptr;
        triangle = nullptr;
        root = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();
}

void GeometryCoverageIntegrationTests::VerifyGeneralTransformBetweenSiblingsAndProjections()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    Canvas^ root = nullptr;

    RunOnUIThread([&]()
    {
        root = safe_cast<Canvas^>(xaml_markup::XamlReader::Load(
            L"<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
            L"        Width='400' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"  <Border x:Name='a' Width='100' Height='100' Background='Blue'/>"
            L"  <Border x:Name='b' Canvas.Left='150' Width='100' Height='100' Background='Red'>"
            L"    <Border.Projection><PlaneProjection RotationY='30'/></Border.Projection>"
            L"  </Border>"
            L"  <Canvas x:Name='singularHost' Canvas.Top='150'>"
            L"    <Border x:Name='singular' Width='100' Height='100' Background='Green'>"
            L"      <Border.RenderTransform><ScaleTransform ScaleX='0'/></Border.RenderTransform>"
            L"      <Border.Projection><PlaneProjection RotationY='30'/></Border.Projection>"
            L"    </Border>"
            L"  </Canvas>"
            L"  <Canvas x:Name='referenceHost' Canvas.Left='150' Canvas.Top='150'>"
            L"    <Border x:Name='reference' Width='100' Height='100' Background='Green'>"
            L"      <Border.Projection><PlaneProjection RotationY='30'/></Border.Projection>"
            L"    </Border>"
            L"  </Canvas>"
            L"</Canvas>"));
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    RunOnUIThread([&]()
    {
        auto a = safe_cast<UIElement^>(root->FindName(L"a"));
        auto b = safe_cast<UIElement^>(root->FindName(L"b"));

        LOG_OUTPUT(L"Siblings: a to the projected b");
        GeneralTransform^ aToB = a->TransformToVisual(b);
        GeneralTransform^ bToA = b->TransformToVisual(a);
        VERIFY_IS_NULL(dynamic_cast<MatrixTransform^>(aToB));
        VERIFY_IS_NULL(dynamic_cast<MatrixTransform^>(bToA));

        // b is rotated around its vertical center line (x = 50), which the projection doesn't move.
        VerifyPoint(aToB->TransformPoint(wf::Point(200, 30)), 50, 30, 0.1f);
        VerifyPoint(aToB->TransformPoint(wf::Point(200, 80)), 50, 80, 0.1f);

        // Away from the axis the projection changes the mapping compared to the plain offset.
        const wf::Point offAxis = aToB->TransformPoint(wf::Point(230, 50));
        LOG_OUTPUT(L"(230, 50) in a maps to (%f, %f) in b", offAxis.X, offAxis.Y);
        VERIFY_IS_GREATER_THAN(std::abs(offAxis.X - 80.0f), 1.0f);

        GeneralTransform^ bFromA = aToB->Inverse;
        VERIFY_IS_NOT_NULL(bFromA);
        for (const wf::Point& point : { wf::Point(200, 30), wf::Point(230, 50), wf::Point(180, 90) })
        {
            const wf::Point inB = aToB->TransformPoint(point);
            VerifyPoint(bFromA->TransformPoint(inB), point.X, point.Y, 0.05f);
            VerifyPoint(bToA->TransformPoint(inB), point.X, point.Y, 0.05f);
        }

        LOG_OUTPUT(L"Parent to a projected child with a singular render transform");
        auto singularHost = safe_cast<UIElement^>(root->FindName(L"singularHost"));
        auto singular = safe_cast<UIElement^>(root->FindName(L"singular"));
        auto referenceHost = safe_cast<UIElement^>(root->FindName(L"referenceHost"));
        auto reference = safe_cast<UIElement^>(root->FindName(L"reference"));

        GeneralTransform^ toSingular = singularHost->TransformToVisual(singular);
        GeneralTransform^ toReference = referenceHost->TransformToVisual(reference);
        VERIFY_IS_NULL(dynamic_cast<MatrixTransform^>(toSingular));
        VERIFY_IS_NULL(dynamic_cast<MatrixTransform^>(toReference));

        // The ScaleX=0 transform can't be inverted and is skipped, leaving only the projection.
        for (const wf::Point& point : { wf::Point(20, 30), wf::Point(70, 60) })
        {
            const wf::Point inSingular = toSingular->TransformPoint(point);
            const wf::Point inReference = toReference->TransformPoint(point);
            VerifyFinite(inSingular);
            VerifyPoint(inSingular, inReference.X, inReference.Y, 0.01f);
        }
        VERIFY_IS_GREATER_THAN(std::abs(toReference->TransformPoint(wf::Point(20, 30)).X - 20.0f), 1.0f);

        // Far outside the element one side is beyond the horizon of the projection; the result is still finite.
        VerifyFinite(toReference->TransformPoint(wf::Point(100000, 50)));
        VerifyFinite(toReference->TransformPoint(wf::Point(-100000, 50)));
    });

    RunOnUIThread([&]()
    {
        root = nullptr;
        wh->WindowContent = nullptr;
    });
    wh->WaitForIdle();
}

void GeometryCoverageIntegrationTests::VerifyPathArcRadiiNumberFormats()
{
    TestCleanupWrapper cleanup;

    bool parsed = false;
    unsigned int figureCount = 0;
    unsigned int segmentCount = 0;
    unsigned int arcCount = 0;
    std::vector<wf::Size> sizes;
    std::vector<wf::Point> points;
    HRESULT signedRadius = S_OK;

    RunOnUIThread([&]()
    {
        // Arc radii are unsigned numbers: a decimal and a negative exponent (2.5, 25e-1), more than nine integer and
        // fraction digits (1234567890, 0.1234567891) and a three digit exponent (1e030).
        Geometry^ geometry = nullptr;
        parsed = TryParsePathData(L"M0,0 A2.5,25e-1 0 0 1 10,0 A1234567890,0.1234567891 0 0 1 20,0 A1e030,5 0 0 1 30,0", geometry);
        auto pathGeometry = dynamic_cast<PathGeometry^>(geometry);
        if (pathGeometry)
        {
            figureCount = pathGeometry->Figures->Size;
            if (figureCount == 1)
            {
                auto segments = pathGeometry->Figures->GetAt(0)->Segments;
                segmentCount = segments->Size;
                for (unsigned int i = 0; i < segmentCount; ++i)
                {
                    if (auto arc = dynamic_cast<ArcSegment^>(segments->GetAt(i)))
                    {
                        ++arcCount;
                        sizes.push_back(arc->Size);
                        points.push_back(arc->Point);
                    }
                }
            }
        }

        try
        {
            xaml_markup::XamlReader::Load(MakePathMarkup(L"M0,0 A-5,5 0 0 1 10,0"));
        }
        catch (Platform::Exception^ e)
        {
            signedRadius = e->HResult;
        }
    });

    LOG_OUTPUT(L"parsed=%d figures=%u segments=%u arcs=%u signedRadius=0x%08X", parsed, figureCount, segmentCount, arcCount, signedRadius);
    VERIFY_IS_TRUE(parsed);
    VERIFY_ARE_EQUAL(1u, figureCount);
    VERIFY_ARE_EQUAL(3u, segmentCount);
    VERIFY_ARE_EQUAL(3u, arcCount);

    const wf::Size expectedSizes[] = { wf::Size(2.5f, 2.5f), wf::Size(1234567890.0f, 0.1234567891f), wf::Size(1e30f, 5.0f) };
    for (unsigned int i = 0; i < arcCount && i < ARRAYSIZE(expectedSizes); ++i)
    {
        LOG_OUTPUT(L"Arc %u: size (%e, %e), expected (%e, %e)", i, sizes[i].Width, sizes[i].Height, expectedSizes[i].Width, expectedSizes[i].Height);
        VERIFY_IS_TRUE(IsClose(expectedSizes[i].Width, sizes[i].Width, std::abs(expectedSizes[i].Width) * 1e-6f));
        VERIFY_IS_TRUE(IsClose(expectedSizes[i].Height, sizes[i].Height, std::abs(expectedSizes[i].Height) * 1e-6f));

        // The flags and end point after each long number are still read from the right position.
        VerifyPoint(points[i], 10.0f * (i + 1), 0);
    }

    // A sign is not allowed in front of a radius; XamlReader.Load reports this as E_XAMLPARSEFAILED.
    VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x802B000A), signedRadius);
}

} } } } } }
