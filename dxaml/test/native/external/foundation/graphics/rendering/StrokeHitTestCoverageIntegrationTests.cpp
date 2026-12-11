// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "StrokeHitTestCoverageIntegrationTests.h"
#include "../HitTestCoverageHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <GuardedUIThreadHelpers.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>
#undef GetCurrentTime

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Shapes;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    using Common::Guarded::RunOnUIThread;

    const double c_pi = 3.14159265358979323846;
    const wchar_t c_ns[] = L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

    struct Pt
    {
        double x = 0;
        double y = 0;
    };

    Pt operator+(Pt a, Pt b) { return { a.x + b.x, a.y + b.y }; }
    Pt operator-(Pt a, Pt b) { return { a.x - b.x, a.y - b.y }; }
    Pt operator*(Pt a, double f) { return { a.x * f, a.y * f }; }
    double Length(Pt a) { return std::sqrt(a.x * a.x + a.y * a.y); }
    Pt Normalized(Pt a) { return a * (1.0 / Length(a)); }

    // A line made of straight segments, a Bezier curve or an arc, sampled finely, with its arc length parameter.
    struct Spine
    {
        std::vector<Pt> points;
        std::vector<double> cumulative;

        void Finish()
        {
            cumulative.assign(1, 0.0);
            for (size_t i = 1; i < points.size(); ++i)
            {
                cumulative.push_back(cumulative.back() + Length(points[i] - points[i - 1]));
            }
        }

        double TotalLength() const { return cumulative.back(); }

        Pt PointAt(double s) const
        {
            s = (std::max)(0.0, (std::min)(s, TotalLength()));
            size_t i = 1;
            while (i + 1 < points.size() && cumulative[i] < s)
            {
                ++i;
            }
            const double span = cumulative[i] - cumulative[i - 1];
            const double f = span > 0 ? (s - cumulative[i - 1]) / span : 0.0;
            return points[i - 1] + (points[i] - points[i - 1]) * f;
        }

        // The distance from p to the line; nearest receives the index of the closest sampled point.
        double DistanceTo(Pt p, size_t* nearest) const
        {
            double best = 1e30;
            for (size_t i = 0; i < points.size(); ++i)
            {
                const double d = Length(points[i] - p);
                if (d < best)
                {
                    best = d;
                    *nearest = i;
                }
            }
            return best;
        }
    };

    Spine PolylineSpine(const std::vector<Pt>& corners, bool closed)
    {
        Spine spine;
        spine.points = corners;
        if (closed)
        {
            spine.points.push_back(corners[0]);
        }
        spine.Finish();
        return spine;
    }

    Spine CubicSpine(Pt p0, Pt p1, Pt p2, Pt p3)
    {
        Spine spine;
        const int steps = 4000;
        for (int i = 0; i <= steps; ++i)
        {
            const double t = static_cast<double>(i) / steps;
            const double u = 1 - t;
            spine.points.push_back(p0 * (u * u * u) + p1 * (3 * u * u * t) + p2 * (3 * u * t * t) + p3 * (t * t * t));
        }
        spine.Finish();
        return spine;
    }

    // From angle 0 (the point right of the center) through sweepDegrees; positive angles run clockwise on the screen.
    Spine ArcSpine(Pt center, double radius, double sweepDegrees)
    {
        Spine spine;
        const int steps = 4000;
        for (int i = 0; i <= steps; ++i)
        {
            const double angle = sweepDegrees * c_pi / 180.0 * i / steps;
            spine.points.push_back({ center.x + radius * std::cos(angle), center.y + radius * std::sin(angle) });
        }
        spine.Finish();
        return spine;
    }

    // Path geometry builders.
    wf::Point ToPoint(Pt p) { return wf::Point(static_cast<float>(p.x), static_cast<float>(p.y)); }

    Path^ MakePath(PathFigure^ figure)
    {
        auto geometry = ref new PathGeometry();
        geometry->Figures->Append(figure);
        auto path = ref new Path();
        path->Data = geometry;
        path->Stroke = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
        return path;
    }

    Path^ PolylinePath(const std::vector<Pt>& corners, bool closed)
    {
        auto figure = ref new PathFigure();
        figure->StartPoint = ToPoint(corners[0]);
        figure->IsClosed = closed;
        for (size_t i = 1; i < corners.size(); ++i)
        {
            auto segment = ref new LineSegment();
            segment->Point = ToPoint(corners[i]);
            figure->Segments->Append(segment);
        }
        return MakePath(figure);
    }

    Path^ CubicPath(Pt p0, Pt p1, Pt p2, Pt p3)
    {
        auto figure = ref new PathFigure();
        figure->StartPoint = ToPoint(p0);
        auto segment = ref new BezierSegment();
        segment->Point1 = ToPoint(p1);
        segment->Point2 = ToPoint(p2);
        segment->Point3 = ToPoint(p3);
        figure->Segments->Append(segment);
        return MakePath(figure);
    }

    ArcSegment^ MakeArc(Pt end, double radius, bool clockwise, bool large)
    {
        auto arc = ref new ArcSegment();
        arc->Point = ToPoint(end);
        arc->Size = wf::Size(static_cast<float>(radius), static_cast<float>(radius));
        arc->SweepDirection = clockwise ? SweepDirection::Clockwise : SweepDirection::Counterclockwise;
        arc->IsLargeArc = large;
        return arc;
    }

    // An arc from the point right of the center, sweepDegrees (at most 270) clockwise or counterclockwise.
    Path^ ArcPath(Pt center, double radius, double sweepDegrees)
    {
        const double angle = sweepDegrees * c_pi / 180.0;
        auto figure = ref new PathFigure();
        figure->StartPoint = ToPoint({ center.x + radius, center.y });
        figure->Segments->Append(MakeArc({ center.x + radius * std::cos(angle), center.y + radius * std::sin(angle) }, radius, sweepDegrees > 0, std::fabs(sweepDegrees) > 180));
        return MakePath(figure);
    }

    Path^ CirclePath(Pt center, double radius)
    {
        auto figure = ref new PathFigure();
        figure->StartPoint = ToPoint({ center.x + radius, center.y });
        figure->IsClosed = true;
        figure->Segments->Append(MakeArc({ center.x - radius, center.y }, radius, true, false));
        figure->Segments->Append(MakeArc({ center.x + radius, center.y }, radius, true, false));
        return MakePath(figure);
    }

    DoubleCollection^ DashesFrom(const std::vector<double>& values)
    {
        auto dashes = ref new DoubleCollection();
        for (double value : values)
        {
            dashes->Append(value);
        }
        return dashes;
    }

    DoubleCollection^ Dashes(std::initializer_list<double> values)
    {
        return DashesFrom(std::vector<double>(values));
    }

    PenLineCap ToCap(const wchar_t* name)
    {
        if (wcscmp(name, L"Round") == 0) { return PenLineCap::Round; }
        if (wcscmp(name, L"Triangle") == 0) { return PenLineCap::Triangle; }
        if (wcscmp(name, L"Square") == 0) { return PenLineCap::Square; }
        return PenLineCap::Flat;
    }

    // Puts the shapes into a canvas that is the window content and waits for layout.
    Canvas^ ShowShapes(const std::vector<Path^>& shapes)
    {
        const auto& wh = TestServices::WindowHelper;
        wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);
        Canvas^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new Canvas();
            root->Width = 800;
            root->Height = 600;
            for (Path^ shape : shapes)
            {
                root->Children->Append(shape);
            }
            wh->WindowContent = root;
        });
        wh->WaitForIdle();
        return root;
    }

    void ReleaseShapes(Canvas^& root, std::vector<Path^>& shapes)
    {
        ReleaseOnUIThread([&]()
        {
            shapes.clear();
            root = nullptr;
            TestServices::WindowHelper->WindowContent = nullptr;
        });
    }

    // Dash lengths in device units; the pattern restarts with a dash at s = 0.
    struct DashInterval
    {
        double begin;
        double end;
        bool dash;
    };

    std::vector<DashInterval> DashIntervals(double length, const std::vector<double>& pattern)
    {
        std::vector<DashInterval> intervals;
        double s = 0;
        for (size_t index = 0; s < length; ++index)
        {
            const double span = pattern[index % pattern.size()];
            intervals.push_back({ s, (std::min)(s + span, length), index % 2 == 0 });
            s += span;
        }
        return intervals;
    }
}

bool StrokeHitTestCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool StrokeHitTestCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool StrokeHitTestCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void StrokeHitTestCoverageIntegrationTests::VerifyRoundJoinStrokeHitTestFollowsCircularArcAtCorners()
{
    TestCleanupWrapper cleanup;
    const double thickness = 40;
    const double radius = thickness / 2;

    // Each polyline runs right 100 and then turns clockwise (on the screen) by the angle.
    struct Corner
    {
        double turnDegrees;
        bool round;
        Pt first, vertex, last;
        Path^ shape;
    };
    std::vector<Corner> corners;
    int row = 0;
    for (const auto& spec : { std::make_pair(45.0, true), std::make_pair(60.0, true), std::make_pair(80.0, true), std::make_pair(60.0, false) })
    {
        const double turn = spec.first * c_pi / 180.0;
        Corner corner;
        corner.turnDegrees = spec.first;
        corner.round = spec.second;
        corner.first = { 60, 70.0 + 140 * row };
        corner.vertex = corner.first + Pt{ 100, 0 };
        corner.last = corner.vertex + Pt{ 100 * std::cos(turn), 100 * std::sin(turn) };
        corners.push_back(corner);
        ++row;
    }

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& corner : corners)
        {
            corner.shape = PolylinePath({ corner.first, corner.vertex, corner.last }, false);
            corner.shape->StrokeThickness = thickness;
            corner.shape->StrokeLineJoin = corner.round ? PenLineJoin::Round : PenLineJoin::Miter;
            shapes.push_back(corner.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]() { ReleaseShapes(root, shapes); });

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& corner : corners)
        {
            // The outside of a clockwise turn is on the left of the direction of travel; its direction is the
            // bisector of the left normals (dy, -dx) of the two segments.
            const double turn = corner.turnDegrees * c_pi / 180.0;
            const Pt bisector = Normalized(Pt{ 0, -1 } + Pt{ std::sin(turn), -std::cos(turn) });
            auto hitAt = [&](double factor)
            {
                const Pt p = corner.vertex + bisector * (factor * radius);
                return IsPointHit(root, corner.shape, static_cast<float>(p.x), static_cast<float>(p.y));
            };
            const std::wstring name = std::wstring(corner.round ? L"Round" : L"Miter") + L" join, turn " + std::to_wstring(static_cast<int>(corner.turnDegrees));

            checker.Expect(hitAt(-0.5), true, name + L", inside of the turn");
            checker.Expect(hitAt(0.5), true, name + L", half the radius outside");
            checker.Expect(hitAt(0.97), true, name + L", just inside the radius");
            if (corner.round)
            {
                checker.Expect(hitAt(1.04), false, name + L", just outside the radius");
                checker.Expect(hitAt(1.5), false, name + L", well outside the radius");
            }
            else
            {
                // The miter tip is at radius / cos(turn / 2) from the vertex.
                checker.Expect(hitAt(1.04), true, name + L", where the miter reaches beyond the radius");
                checker.Expect(hitAt(1.4), false, name + L", beyond the miter tip");
            }
        }
    });
    checker.Verify(20);
}

void StrokeHitTestCoverageIntegrationTests::VerifyStartAndEndLineCapsStrokeHitTestShapes()
{
    TestCleanupWrapper cleanup;
    const double thickness = 40;

    struct Line
    {
        const wchar_t* startCap;
        const wchar_t* endCap;
        double y;
        Path^ shape;
    };
    // The Triangle end cap is not checked: see the comment at the end of the test.
    std::vector<Line> lines = {
        { L"Flat", L"Flat", 60, nullptr },
        { L"Triangle", L"Flat", 150, nullptr },
        { L"Round", L"Square", 240, nullptr },
        { L"Square", L"Flat", 330, nullptr },
    };
    const double x0 = 200;
    const double x1 = 500;

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& line : lines)
        {
            line.shape = PolylinePath({ { x0, line.y }, { x1, line.y } }, false);
            line.shape->StrokeThickness = thickness;
            line.shape->StrokeStartLineCap = ToCap(line.startCap);
            line.shape->StrokeEndLineCap = ToCap(line.endCap);
            shapes.push_back(line.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]() { ReleaseShapes(root, shapes); });

    // Points beyond the end of the line: outward distance u and sideways distance v, with the pen radius 20.
    struct Probe { double u; double v; };
    const Probe probes[] = { { 17, 0 }, { 21, 0 }, { 5, 14 }, { 5, 16 }, { 18, 18 } };
    auto expected = [](const wchar_t* cap, size_t probe)
    {
        static const bool flat[] = { false, false, false, false, false };
        static const bool round[] = { true, false, true, true, false };      // the half circle of the pen
        static const bool triangle[] = { true, false, true, false, false };  // apex at distance 20, base of width 40
        static const bool square[] = { true, false, true, true, true };
        if (wcscmp(cap, L"Round") == 0) { return round[probe]; }
        if (wcscmp(cap, L"Triangle") == 0) { return triangle[probe]; }
        if (wcscmp(cap, L"Square") == 0) { return square[probe]; }
        return flat[probe];
    };

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& line : lines)
        {
            const std::wstring name = std::wstring(line.startCap) + L"/" + line.endCap + L" line";
            checker.Expect(IsPointHit(root, line.shape, static_cast<float>((x0 + x1) / 2), static_cast<float>(line.y)), true, name + L", body");
            checker.Expect(IsPointHit(root, line.shape, static_cast<float>((x0 + x1) / 2), static_cast<float>(line.y + 25)), false, name + L", beside the body");
            for (size_t i = 0; i < ARRAYSIZE(probes); ++i)
            {
                const Probe& p = probes[i];
                checker.Expect(IsPointHit(root, line.shape, static_cast<float>(x0 - p.u), static_cast<float>(line.y + p.v)), expected(line.startCap, i),
                    DescribePoint((name + L", start cap").c_str(), p.u, p.v));
                if (wcscmp(line.endCap, L"Triangle") != 0)
                {
                    checker.Expect(IsPointHit(root, line.shape, static_cast<float>(x1 + p.u), static_cast<float>(line.y + p.v)), expected(line.endCap, i),
                        DescribePoint((name + L", end cap").c_str(), p.u, p.v));
                }
            }
        }
    });
    checker.Verify(45);

    // PRODUCT CONCERN: with StrokeEndLineCap=Triangle, hit testing covers the square minus the triangle instead of
    // the triangle (CStrokeHitTestSink::CapTriangle): the points on the line beyond the end miss and the corners hit.
    // A Triangle start cap also turns the other end's Round cap into a full square (Triangle/Round line).
    // Once fixed, add Triangle as an end cap here with the same expectations as the start cap, and Triangle/Round.
}

void StrokeHitTestCoverageIntegrationTests::VerifyDashCapsStrokeHitTestShapes()
{
    TestCleanupWrapper cleanup;
    const double thickness = 10;   // radius 5; the dash array {2, 4} gives 20 on and 40 off.

    struct Line
    {
        const wchar_t* cap;
        double y;
        Path^ shape;
    };
    std::vector<Line> lines = { { L"Flat", 60, nullptr }, { L"Round", 130, nullptr }, { L"Triangle", 200, nullptr }, { L"Square", 270, nullptr } };
    const double x0 = 100;
    const double x1 = 500;

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& line : lines)
        {
            line.shape = PolylinePath({ { x0, line.y }, { x1, line.y } }, false);
            line.shape->StrokeThickness = thickness;
            line.shape->StrokeDashArray = Dashes({ 2, 4 });
            line.shape->StrokeDashCap = ToCap(line.cap);
            shapes.push_back(line.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]() { ReleaseShapes(root, shapes); });

    // Dashes cover [100, 120], [160, 180], [220, 240], ... Points beyond the end of the dash at 180 (outward u,
    // sideways v), and before the start of the dash at 220.
    struct Probe { double u; double v; };
    const Probe probes[] = { { 2, 4 }, { 4.5, 4.5 }, { 7, 0 }, { 3, 0 } };
    auto expected = [](const wchar_t* cap, size_t probe)
    {
        static const bool flat[] = { false, false, false, false };
        static const bool round[] = { true, false, false, true };
        static const bool triangle[] = { false, false, false, true };
        static const bool square[] = { true, true, false, true };
        if (wcscmp(cap, L"Round") == 0) { return round[probe]; }
        if (wcscmp(cap, L"Triangle") == 0) { return triangle[probe]; }
        if (wcscmp(cap, L"Square") == 0) { return square[probe]; }
        return flat[probe];
    };

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& line : lines)
        {
            const std::wstring name = std::wstring(line.cap) + L" dash cap";
            checker.Expect(IsPointHit(root, line.shape, 170, static_cast<float>(line.y)), true, name + L", center of the dash at 160-180");
            if (wcscmp(line.cap, L"Triangle") == 0)
            {
                // PRODUCT CONCERN: a Triangle dash cap makes the hit test of the whole dashed line solid: the gap
                // centers and the points beyond the dash ends hit (CStrokeHitTestSink::CapTriangle with the dasher).
                // Once fixed, check the gaps and cap shapes for Triangle like for the other caps.
                continue;
            }
            checker.Expect(IsPointHit(root, line.shape, 200, static_cast<float>(line.y)), false, name + L", center of the gap at 180-220");
            for (size_t i = 0; i < ARRAYSIZE(probes); ++i)
            {
                const Probe& p = probes[i];
                checker.Expect(IsPointHit(root, line.shape, static_cast<float>(180 + p.u), static_cast<float>(line.y + p.v)), expected(line.cap, i),
                    DescribePoint((name + L", end of a dash").c_str(), p.u, p.v));
                checker.Expect(IsPointHit(root, line.shape, static_cast<float>(220 - p.u), static_cast<float>(line.y + p.v)), expected(line.cap, i),
                    DescribePoint((name + L", start of a dash").c_str(), p.u, p.v));
            }
        }
    });
    checker.Verify(30);
}

void StrokeHitTestCoverageIntegrationTests::VerifyHairpinJoinsStrokeHitTestExtents()
{
    TestCleanupWrapper cleanup;
    const double thickness = 20;   // radius 10

    struct Hairpin
    {
        PenLineJoin join;
        const wchar_t* name;
        double y;
        Path^ shape;
    };
    std::vector<Hairpin> hairpins = { { PenLineJoin::Bevel, L"Bevel", 80, nullptr }, { PenLineJoin::Round, L"Round", 200, nullptr }, { PenLineJoin::Miter, L"Miter", 320, nullptr } };

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& hairpin : hairpins)
        {
            hairpin.shape = PolylinePath({ { 100, hairpin.y }, { 200, hairpin.y }, { 100, hairpin.y } }, false);
            hairpin.shape->StrokeThickness = thickness;
            hairpin.shape->StrokeLineJoin = hairpin.join;
            shapes.push_back(hairpin.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]() { ReleaseShapes(root, shapes); });

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& h : hairpins)
        {
            auto hit = [&](double x, double dy) { return IsPointHit(root, h.shape, static_cast<float>(x), static_cast<float>(h.y + dy)); };
            const std::wstring name = std::wstring(h.name) + L" hairpin";
            checker.Expect(hit(150, 0), true, name + L", body");
            checker.Expect(hit(195, 0), true, name + L", just before the vertex");
            checker.Expect(hit(150, 12), false, name + L", beside the body");
            switch (h.join)
            {
            case PenLineJoin::Bevel:
                checker.Expect(hit(205, 0), false, name + L", beyond the vertex");
                checker.Expect(hit(205, 5), false, name + L", beyond the vertex, off the line");
                break;
            case PenLineJoin::Round:
                checker.Expect(hit(205, 0), true, name + L", within the radius of the vertex");
                checker.Expect(hit(205, 5), true, name + L", within the radius of the vertex, off the line");
                checker.Expect(hit(205, 12), false, name + L", outside the radius of the vertex");
                checker.Expect(hit(215, 0), false, name + L", beyond the radius of the vertex");
                break;
            default:
                // The miter extends beyond the vertex, but not past the miter limit or beyond the pen width.
                checker.Expect(hit(205, 5), true, name + L", beyond the vertex");
                checker.Expect(hit(215, 0), true, name + L", further beyond the vertex");
                checker.Expect(hit(215, 12), false, name + L", beyond the pen width");
                checker.Expect(hit(330, 0), false, name + L", beyond the miter limit");
                break;
            }
        }
    });
    checker.Verify(19);
}

void StrokeHitTestCoverageIntegrationTests::VerifyDashedClosedFiguresStrokeHitTestFollowsDashPattern()
{
    TestCleanupWrapper cleanup;
    const double thickness = 10;
    const double radius = thickness / 2;

    struct Figure
    {
        std::wstring name;
        std::vector<double> units;     // dash lengths in units of the thickness, as in StrokeDashArray
        std::vector<double> pattern;   // dash lengths in device units
        Spine spine;
        std::vector<Pt> corners;       // for polygons
        bool closed;
        Path^ shape;
    };
    std::vector<Figure> figures;

    // Three squares of side 200 whose corners fall on the start of a dash ({2, 2}: period 40), inside a dash
    // ({5, 3}: period 80, corners at 40 of 80) and inside a gap ({3, 4}: period 70, corners at 60, 50, 40 of 70).
    const double side = 200;
    int column = 0;
    for (const auto& pattern : { std::vector<double>{ 2, 2 }, std::vector<double>{ 5, 3 }, std::vector<double>{ 3, 4 } })
    {
        Figure figure;
        figure.units = pattern;
        figure.name = L"square " + std::to_wstring(static_cast<int>(pattern[0])) + L"/" + std::to_wstring(static_cast<int>(pattern[1]));
        for (double units : pattern) { figure.pattern.push_back(units * thickness); }
        const double x0 = 30 + 250.0 * column;
        figure.corners = { { x0, 30 }, { x0 + side, 30 }, { x0 + side, 30 + side }, { x0, 30 + side } };
        figure.spine = PolylineSpine(figure.corners, true);
        figure.closed = true;
        figures.push_back(figure);
        ++column;
    }
    {
        Figure circle;
        circle.name = L"circle 4/4";
        circle.units = { 4, 4 };
        circle.pattern = { 40, 40 };
        const Pt center{ 150, 400 };
        circle.spine = ArcSpine(center, 95, 360);
        circle.closed = true;
        figures.push_back(circle);

        Figure curve;
        curve.name = L"curve 4/4";
        curve.units = { 4, 4 };
        curve.pattern = { 40, 40 };
        curve.spine = CubicSpine({ 300, 330 }, { 380, 200 }, { 560, 580 }, { 760, 340 });
        curve.closed = false;
        figures.push_back(curve);
    }

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (size_t i = 0; i < figures.size(); ++i)
        {
            Figure& figure = figures[i];
            if (i < 3)
            {
                figure.shape = PolylinePath(figure.corners, true);
            }
            else if (i == 3)
            {
                figure.shape = CirclePath({ 150, 400 }, 95);
            }
            else
            {
                figure.shape = CubicPath({ 300, 330 }, { 380, 200 }, { 560, 580 }, { 760, 340 });
            }
            figure.shape->StrokeThickness = thickness;
            figure.shape->StrokeDashArray = DashesFrom(figure.units);
            shapes.push_back(figure.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]() { ReleaseShapes(root, shapes); });

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& figure : figures)
        {
            const double total = figure.spine.TotalLength();
            LOG_OUTPUT(L"%s: length %.1f", figure.name.c_str(), total);
            // Centers of the dashes and of the gaps. A closed figure's first and last intervals meet at the closing
            // point and are not checked, nor are intervals that are cut short.
            for (const auto& interval : DashIntervals(total, figure.pattern))
            {
                const double length = interval.end - interval.begin;
                const bool nearClosure = figure.closed && (interval.begin < 15 || interval.end > total - 15);
                if (length < 12 || nearClosure)
                {
                    continue;
                }
                const Pt p = figure.spine.PointAt((interval.begin + interval.end) / 2);
                checker.Expect(IsPointHit(root, figure.shape, static_cast<float>(p.x), static_cast<float>(p.y)), interval.dash,
                    DescribePoint((figure.name + (interval.dash ? L", dash center" : L", gap center")).c_str(), p.x, p.y));
            }

            // The join of a corner is drawn when a dash spans the corner and not when it is inside a gap. A corner
            // is checked when it is far enough from the ends of the dash or gap around it (1.5 pen radii).
            for (size_t c = 0; c < figure.corners.size(); ++c)
            {
                double along = 0;
                for (size_t k = 0; k < c; ++k)
                {
                    along += Length(figure.corners[k + 1] - figure.corners[k]);
                }
                if (c == 0)
                {
                    continue;   // The closing point.
                }
                for (const auto& interval : DashIntervals(total, figure.pattern))
                {
                    if (along > interval.begin && along < interval.end && (along - interval.begin) >= 1.5 * radius && (interval.end - along) >= 1.5 * radius)
                    {
                        // The point outside the corner, on the diagonal, inside the miter square of the pen.
                        const Pt corner = figure.corners[c];
                        const Pt center{ figure.corners[0].x + side / 2, figure.corners[0].y + side / 2 };
                        const Pt outward = Normalized(corner - center);
                        const Pt p = corner + outward * (0.9 * radius);
                        checker.Expect(IsPointHit(root, figure.shape, static_cast<float>(p.x), static_cast<float>(p.y)), interval.dash,
                            DescribePoint((figure.name + (interval.dash ? L", corner inside a dash" : L", corner inside a gap")).c_str(), corner.x, corner.y));
                    }
                }
            }
        }
    });
    checker.Verify(100);
}

void StrokeHitTestCoverageIntegrationTests::VerifyCurvedStrokeHitTestMatchesDistanceFromCurve()
{
    TestCleanupWrapper cleanup;

    struct Curve
    {
        const wchar_t* name;
        double thickness;
        Spine spine;
        Path^ shape;
    };
    std::vector<Curve> curves;
    // Tight arches turning clockwise and counterclockwise, with a pen radius of 60 on curves whose radius of
    // curvature is smaller than that, and circle arcs of radius 30 under a pen radius of 50.
    curves.push_back({ L"cubic arch, clockwise", 120, CubicSpine({ 100, 250 }, { 100, 100 }, { 200, 100 }, { 200, 250 }), nullptr });
    curves.push_back({ L"cubic arch, counterclockwise", 120, CubicSpine({ 350, 100 }, { 350, 250 }, { 450, 250 }, { 450, 100 }), nullptr });
    curves.push_back({ L"arc, clockwise", 100, ArcSpine({ 620, 120 }, 30, 270), nullptr });
    curves.push_back({ L"arc, counterclockwise", 100, ArcSpine({ 620, 400 }, 30, -270), nullptr });

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        curves[0].shape = CubicPath({ 100, 250 }, { 100, 100 }, { 200, 100 }, { 200, 250 });
        curves[1].shape = CubicPath({ 350, 100 }, { 350, 250 }, { 450, 250 }, { 450, 100 });
        curves[2].shape = ArcPath({ 620, 120 }, 30, 270);
        curves[3].shape = ArcPath({ 620, 400 }, 30, -270);
        for (auto& curve : curves)
        {
            curve.shape->StrokeThickness = curve.thickness;
            shapes.push_back(curve.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]() { ReleaseShapes(root, shapes); });

    HitChecker checker;
    std::vector<int> comparedPerCurve;
    RunOnUIThread([&]()
    {
        for (const auto& curve : curves)
        {
            const double radius = curve.thickness / 2;
            double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
            for (const Pt& p : curve.spine.points)
            {
                minX = (std::min)(minX, p.x); maxX = (std::max)(maxX, p.x);
                minY = (std::min)(minY, p.y); maxY = (std::max)(maxY, p.y);
            }
            int compared = 0;
            for (double y = minY - radius - 6; y <= maxY + radius + 6; y += 12)
            {
                for (double x = minX - radius - 6; x <= maxX + radius + 6; x += 12)
                {
                    size_t nearest = 0;
                    const double distance = curve.spine.DistanceTo({ x, y }, &nearest);
                    // Skip points near the boundary, and points whose closest curve point is at an end, where the
                    // flat cap cuts the stroke.
                    const size_t last = curve.spine.points.size() - 1;
                    if (std::fabs(distance - radius) < 1.5 || nearest < last / 50 || nearest > last - last / 50)
                    {
                        continue;
                    }
                    ++compared;
                    checker.Expect(IsPointHit(root, curve.shape, static_cast<float>(x), static_cast<float>(y)), distance < radius,
                        DescribePoint(curve.name, x, y));
                }
            }
            comparedPerCurve.push_back(compared);
        }
    });
    VERIFY_ARE_EQUAL(curves.size(), comparedPerCurve.size());
    for (size_t i = 0; i < comparedPerCurve.size(); ++i)
    {
        LOG_OUTPUT(L"%s: %d points compared", curves[i].name, comparedPerCurve[i]);
        VERIFY_IS_TRUE(comparedPerCurve[i] > 100);
    }
    checker.Verify(500);
}

void StrokeHitTestCoverageIntegrationTests::VerifyThinAndDegenerateStrokesStrokeHitTest()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

    Canvas^ root = nullptr;
    xaml_shapes::Path^ thin = nullptr;
    xaml_shapes::Path^ thinCurved = nullptr;
    xaml_shapes::Path^ tinyDashes = nullptr;
    xaml_shapes::Path^ point = nullptr;
    xaml_shapes::Path^ zeroRadiusArc = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            thin = thinCurved = tinyDashes = point = zeroRadiusArc = nullptr;
            root = nullptr;
            wh->WindowContent = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        root = safe_cast<Canvas^>(xaml_markup::XamlReader::Load(ref new Platform::String((std::wstring(L"<Canvas ") + c_ns + L" Width='800' Height='600'>"
            L"  <Path x:Name='thin' Data='M 50,50 L 250,50 L 250,150' Stroke='Red' StrokeThickness='0.001'/>"
            L"  <Path x:Name='thinCurved' Data='M 300,50 L 500,50 Q 550,100 600,50' Stroke='Red' StrokeThickness='0.3'/>"
            L"  <Path x:Name='tinyDashes' Data='M 50,250 L 350,250' Stroke='Red' StrokeThickness='20' StrokeDashArray='0.001 0.001'/>"
            L"  <Path x:Name='point' Data='M 450,250' Stroke='Red' StrokeThickness='10'/>"
            L"  <Path x:Name='zeroRadiusArc' Data='M 50,400 A 0,0 0 0 1 150,400' Stroke='Red' StrokeThickness='10'/>"
            L"</Canvas>").c_str())));
        thin = safe_cast<Path^>(root->FindName(L"thin"));
        thinCurved = safe_cast<Path^>(root->FindName(L"thinCurved"));
        tinyDashes = safe_cast<Path^>(root->FindName(L"tinyDashes"));
        point = safe_cast<Path^>(root->FindName(L"point"));
        zeroRadiusArc = safe_cast<Path^>(root->FindName(L"zeroRadiusArc"));
        wh->WindowContent = root;
    });
    wh->WaitForIdle();

    HitChecker checker;
    RunOnUIThread([&]()
    {
        // Strokes thinner than the hit-test tolerance still hit along the path and not 5 away from it.
        for (Path^ shape : { thin })
        {
            checker.Expect(IsPointHit(root, shape, 150, 50), true, L"hairline, along the first segment");
            checker.Expect(IsPointHit(root, shape, 250, 100), true, L"hairline, along the second segment");
            checker.Expect(IsPointHit(root, shape, 150, 55), false, L"hairline, 5 from the first segment");
        }
        checker.Expect(IsPointHit(root, thinCurved, 400, 50), true, L"0.3 thick line, along the line");
        checker.Expect(IsPointHit(root, thinCurved, 550, 75), true, L"0.3 thick line, along the curve");
        checker.Expect(IsPointHit(root, thinCurved, 400, 55), false, L"0.3 thick line, 5 from the line");

        // Dashes much shorter than the tolerance leave no gaps.
        for (double x : { 60.0, 120.0, 200.0, 280.0, 340.0 })
        {
            checker.Expect(IsPointHit(root, tinyDashes, static_cast<float>(x), 250), true, DescribePoint(L"tiny dashes, on the line", x, 250));
            checker.Expect(IsPointHit(root, tinyDashes, static_cast<float>(x), 265), false, DescribePoint(L"tiny dashes, 15 from the line", x, 265));
        }

        // A figure with a single point has no stroke.
        checker.Expect(IsPointHit(root, point, 450, 250), false, L"single point figure");

        // An arc with a zero radius is drawn as a straight line from its start to its end.
        checker.Expect(IsPointHit(root, zeroRadiusArc, 100, 400), true, L"zero radius arc, middle");
        checker.Expect(IsPointHit(root, zeroRadiusArc, 60, 400), true, L"zero radius arc, near the start");
        checker.Expect(IsPointHit(root, zeroRadiusArc, 100, 407), false, L"zero radius arc, 7 from the line");
    });
    checker.Verify(20);
}

} } } } } }
