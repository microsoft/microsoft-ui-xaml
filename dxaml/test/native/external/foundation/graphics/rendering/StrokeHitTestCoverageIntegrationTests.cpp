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

    struct CurveCase
    {
        const wchar_t* name;
        double thickness;
        Spine spine;
        Path^ shape;
    };

    // Compares the hit test with the distance from the curve for the points of a grid around it: a point is hit if it is closer
    // than the pen radius. Points near the boundary of the stroke and points whose closest curve point is at an end, where
    // the flat cap cuts the stroke, are skipped. Returns the number of points compared. UI thread.
    int CompareCurveHitTestWithDistance(Canvas^ root, const CurveCase& curve, HitChecker& checker)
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
        return compared;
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
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : corners) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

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

                // The outside of the join is a circular arc around the vertex between the normals of the two segments: sweep
                // it, so that the wedge reaches both of its ends and the rail continues from the end of the arc.
                const double firstAngle = -c_pi / 2;
                for (int step = 0; step <= 12; ++step)
                {
                    const double angle = firstAngle + turn * step / 12.0;
                    const Pt direction = { std::cos(angle), std::sin(angle) };
                    auto hitOnArc = [&](double factor)
                    {
                        const Pt p = corner.vertex + direction * (factor * radius);
                        return IsPointHit(root, corner.shape, static_cast<float>(p.x), static_cast<float>(p.y));
                    };
                    const std::wstring where = name + L", arc step " + std::to_wstring(step);
                    checker.Expect(hitOnArc(0.9), true, where + L", inside the arc");
                    checker.Expect(hitOnArc(1.06), false, where + L", just outside the arc");
                    checker.Expect(hitOnArc(1.15), false, where + L", outside the arc");
                }

                // Along the edges next to the join, at the same side as the arc: hit inside the pen radius, miss outside it.
                const Pt incoming = { 1, 0 };
                const Pt outgoing = { std::cos(turn), std::sin(turn) };
                const Pt incomingNormal = { 0, -1 };
                const Pt outgoingNormal = { std::sin(turn), -std::cos(turn) };
                for (double along : { 0.0, 3.0, 8.0, 20.0 })
                {
                    const Pt afterInside = corner.vertex + outgoing * along + outgoingNormal * (0.96 * radius);
                    const Pt afterOutside = corner.vertex + outgoing * along + outgoingNormal * (1.06 * radius);
                    const Pt beforeInside = corner.vertex - incoming * along + incomingNormal * (0.96 * radius);
                    const Pt beforeOutside = corner.vertex - incoming * along + incomingNormal * (1.06 * radius);
                    const std::wstring where = name + L", " + std::to_wstring(static_cast<int>(along)) + L" along the edge";
                    checker.Expect(IsPointHit(root, corner.shape, static_cast<float>(afterInside.x), static_cast<float>(afterInside.y)), true, where + L" after the join, inside");
                    checker.Expect(IsPointHit(root, corner.shape, static_cast<float>(afterOutside.x), static_cast<float>(afterOutside.y)), false, where + L" after the join, outside");
                    checker.Expect(IsPointHit(root, corner.shape, static_cast<float>(beforeInside.x), static_cast<float>(beforeInside.y)), true, where + L" before the join, inside");
                    checker.Expect(IsPointHit(root, corner.shape, static_cast<float>(beforeOutside.x), static_cast<float>(beforeOutside.y)), false, where + L" before the join, outside");
                }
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
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : lines) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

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
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : lines) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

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
        bool longReturn = false;   // the returning segment runs past the start of the first one
    };
    std::vector<Hairpin> hairpins = { { PenLineJoin::Bevel, L"Bevel", 80, nullptr }, { PenLineJoin::Round, L"Round", 200, nullptr }, { PenLineJoin::Miter, L"Miter", 320, nullptr },
        { PenLineJoin::Bevel, L"Bevel, long return", 400, nullptr, true }, { PenLineJoin::Round, L"Round, long return", 470, nullptr, true },
        { PenLineJoin::Miter, L"Miter, long return", 540, nullptr, true } };

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& hairpin : hairpins)
        {
            hairpin.shape = hairpin.longReturn ? PolylinePath({ { 200, hairpin.y }, { 300, hairpin.y }, { 100, hairpin.y } }, false)
                                               : PolylinePath({ { 100, hairpin.y }, { 200, hairpin.y }, { 100, hairpin.y } }, false);
            hairpin.shape->StrokeThickness = thickness;
            hairpin.shape->StrokeLineJoin = hairpin.join;
            shapes.push_back(hairpin.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : hairpins) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& h : hairpins)
        {
            auto hit = [&](double x, double dy) { return IsPointHit(root, h.shape, static_cast<float>(x), static_cast<float>(h.y + dy)); };
            const std::wstring name = std::wstring(h.name) + L" hairpin";
            if (h.longReturn)
            {
                // The segment returns past the start of the first one, so the part beyond the start is covered by the
                // returning segment alone: its rails must continue from the right sides after the turn.
                for (double x : { 120.0, 150.0, 180.0, 250.0 })
                {
                    checker.Expect(hit(x, 0), true, name + L", on the line, x " + std::to_wstring(static_cast<int>(x)));
                    checker.Expect(hit(x, 8), true, name + L", 8 below the line, x " + std::to_wstring(static_cast<int>(x)));
                    checker.Expect(hit(x, -8), true, name + L", 8 above the line, x " + std::to_wstring(static_cast<int>(x)));
                    checker.Expect(hit(x, 14), false, name + L", 14 below the line, x " + std::to_wstring(static_cast<int>(x)));
                    checker.Expect(hit(x, -14), false, name + L", 14 above the line, x " + std::to_wstring(static_cast<int>(x)));
                }
                checker.Expect(hit(105, 0), true, name + L", just before the end of the returning segment");
                checker.Expect(hit(95, 0), false, name + L", beyond the end of the returning segment");
                continue;
            }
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
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : figures) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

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

    std::vector<CurveCase> curves;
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
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : curves) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

    HitChecker checker;
    std::vector<int> comparedPerCurve;
    RunOnUIThread([&]()
    {
        for (const auto& curve : curves)
        {
            comparedPerCurve.push_back(CompareCurveHitTestWithDistance(root, curve, checker));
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

void StrokeHitTestCoverageIntegrationTests::VerifyCuspedLoopedAndSCurvedCubicStrokesHitTestMatchesDistanceFromCurve()
{
    TestCleanupWrapper cleanup;

    // Cubics whose tangent reverses at a cusp, loops, bends back and changes its turning direction (an S), so that the
    // offset rails fold and unfold on either side of the stroke, in both traversal directions.
    struct Spec
    {
        const wchar_t* name;
        double thickness;
        Pt origin;
        Pt p[4];
    };
    const Spec specs[] = {
        { L"cusp", 60, { 40, 100 }, { { 0, 0 }, { 100, 100 }, { 0, 100 }, { 100, 0 } } },
        { L"cusp, reversed", 60, { 300, 100 }, { { 100, 0 }, { 0, 100 }, { 100, 100 }, { 0, 0 } } },
        { L"near cusp", 60, { 560, 100 }, { { 0, 0 }, { 100, 100 }, { 0, 110 }, { 100, 0 } } },
        { L"loop", 60, { 40, 330 }, { { 0, 0 }, { 150, 150 }, { -50, 150 }, { 100, 0 } } },
        { L"S curve", 80, { 330, 330 }, { { 0, 0 }, { 0, 100 }, { 100, 0 }, { 100, 100 } } },
        { L"hook", 80, { 560, 330 }, { { 0, 0 }, { 100, 0 }, { 100, 100 }, { 20, 100 } } },
    };
    const double scale = 1.5;

    std::vector<CurveCase> curves;
    for (const Spec& spec : specs)
    {
        Pt q[4];
        for (int i = 0; i < 4; ++i)
        {
            q[i] = spec.origin + spec.p[i] * scale;
        }
        curves.push_back({ spec.name, spec.thickness, CubicSpine(q[0], q[1], q[2], q[3]), nullptr });
    }

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (size_t i = 0; i < curves.size(); ++i)
        {
            Pt q[4];
            for (int j = 0; j < 4; ++j)
            {
                q[j] = specs[i].origin + specs[i].p[j] * scale;
            }
            curves[i].shape = CubicPath(q[0], q[1], q[2], q[3]);
            curves[i].shape->StrokeThickness = curves[i].thickness;
            shapes.push_back(curves[i].shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : curves) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

    HitChecker checker;
    std::vector<int> comparedPerCurve;
    RunOnUIThread([&]()
    {
        for (const auto& curve : curves)
        {
            comparedPerCurve.push_back(CompareCurveHitTestWithDistance(root, curve, checker));
        }
    });
    VERIFY_ARE_EQUAL(curves.size(), comparedPerCurve.size());
    for (size_t i = 0; i < comparedPerCurve.size(); ++i)
    {
        LOG_OUTPUT(L"%s: %d points compared", curves[i].name, comparedPerCurve[i]);
        VERIFY_IS_TRUE(comparedPerCurve[i] > 100);
    }
    checker.Verify(600);
}

void StrokeHitTestCoverageIntegrationTests::VerifyTinyDashArrayHitTestFollowsTheScaledUpDashes()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

    // A dash array of 0.001 and 0.001 times the thickness of 20 is only 0.04 long, below the minimum of 0.1, so it is scaled
    // up to 0.1 with its proportions: dashes of 0.05 from the start of the line, each followed by a gap of 0.05. Without
    // the scaling the dash would be 0.02 long; with a wrong scale it would be almost nothing.
    Canvas^ root = nullptr;
    xaml_shapes::Path^ shortPath = nullptr;
    xaml_shapes::Path^ longPath = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            shortPath = nullptr;
            longPath = nullptr;
            root = nullptr;
            wh->WindowContent = nullptr;
        });
    });
    RunOnUIThread([&]()
    {
        root = safe_cast<Canvas^>(xaml_markup::XamlReader::Load(ref new Platform::String((std::wstring(L"<Canvas ") + c_ns + L" Width='800' Height='600'>"
            L"  <Path x:Name='shortPath' Data='M 100,100 L 100.06,100' Stroke='Red' StrokeThickness='20' StrokeDashArray='0.001 0.001'/>"
            L"  <Path x:Name='longPath' Data='M 100,300 L 100.45,300' Stroke='Red' StrokeThickness='20' StrokeDashArray='0.001 0.001'/>"
            L"</Canvas>").c_str())));
        shortPath = safe_cast<Path^>(root->FindName(L"shortPath"));
        longPath = safe_cast<Path^>(root->FindName(L"longPath"));
        wh->WindowContent = root;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(shortPath);
    VERIFY_IS_NOT_NULL(longPath);

    HitChecker checker;
    RunOnUIThread([&]()
    {
        // The line of 0.06 holds one dash of 0.05 (flat caps); the points checked are well inside the dash or beyond the line.
        for (float x : { 100.005f, 100.02f, 100.03f, 100.045f })
        {
            checker.Expect(IsPointHit(root, shortPath, x, 100), true, DescribePoint(L"short line, in the dash", x, 100));
            checker.Expect(IsPointHit(root, shortPath, x, 109.5f), true, DescribePoint(L"short line, in the dash, near the side", x, 109.5));
            checker.Expect(IsPointHit(root, shortPath, x, 90.5f), true, DescribePoint(L"short line, in the dash, near the other side", x, 90.5));
            checker.Expect(IsPointHit(root, shortPath, x, 110.5f), false, DescribePoint(L"short line, in the dash, beyond the pen", x, 110.5));
            checker.Expect(IsPointHit(root, shortPath, x, 89.5f), false, DescribePoint(L"short line, in the dash, beyond the other side", x, 89.5));
        }
        for (float x : { 99.99f, 100.07f })
        {
            checker.Expect(IsPointHit(root, shortPath, x, 100), false, DescribePoint(L"short line, outside the dash", x, 100));
        }

        // The line of 0.45 alternates dashes and gaps of 0.05, which a tiny rectangle tells apart.
        for (float x : { 100.005f, 100.11f, 100.21f, 100.31f, 100.41f })
        {
            checker.Expect(IsRectHit(root, longPath, x, 299.995f, 0.01f), true, DescribePoint(L"long line, rectangle in a dash", x, 300));
        }
        for (float x : { 100.065f, 100.165f, 100.265f })
        {
            checker.Expect(IsRectHit(root, longPath, x, 299.995f, 0.01f), false, DescribePoint(L"long line, rectangle in a gap", x, 300));
        }
    });
    checker.Verify(30);
}

void StrokeHitTestCoverageIntegrationTests::VerifyTinyDashArrayIsScaledUpAndRendersHalfCovered()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);

    // A dash array whose total length (0.002 times the thickness of 20) is below the minimum of 0.1 is scaled up to 0.1,
    // keeping the proportions: dashes and gaps of 0.05 each, which the rasterizer covers by half. A pattern that
    // collapsed the dashes would leave the stroke nearly transparent, and one that dropped the gaps fully opaque.
    Canvas^ root = nullptr;
    xaml_shapes::Path^ tiny = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            tiny = nullptr;
            root = nullptr;
            wh->WindowContent = nullptr;
        });
    });
    RunOnUIThread([&]()
    {
        root = safe_cast<Canvas^>(xaml_markup::XamlReader::Load(ref new Platform::String((std::wstring(L"<Canvas ") + c_ns + L" Width='800' Height='600'>"
            L"  <Path x:Name='tiny' Data='M 10,200 L 310,200' Stroke='Red' StrokeThickness='20' StrokeDashArray='0.001 0.001'/>"
            L"</Canvas>").c_str())));
        tiny = safe_cast<Path^>(root->FindName(L"tiny"));
        wh->WindowContent = root;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(tiny);

    // The capture is cropped to the stroke: 300 wide and 20 high.
    auto capture = CaptureElement(tiny, 1.0);
    VERIFY_ARE_EQUAL(300, capture->width);
    VERIFY_ARE_EQUAL(20, capture->height);
    for (int x : { 20, 100, 150, 220, 280 })
    {
        for (int y : { 3, 10, 16 })
        {
            const uint32_t pixel = capture->pixels[static_cast<size_t>(y) * capture->width + x];
            const uint32_t alpha = pixel >> 24;
            const uint32_t red = (pixel >> 16) & 0xFF;
            LOG_OUTPUT(L"Pixel (%d, %d) = %08x", x, y, pixel);
            VERIFY_IS_TRUE(alpha >= 0x60 && alpha <= 0xA0);
            // Premultiplied: the red channel follows the alpha of the red stroke.
            VERIFY_IS_TRUE(red >= alpha - 4 && red <= alpha + 4);
        }
    }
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
    xaml_shapes::Path^ pointSegment = nullptr;
    xaml_shapes::Path^ zeroRadiusArc = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            thin = thinCurved = tinyDashes = point = pointSegment = zeroRadiusArc = nullptr;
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
            L"  <Path x:Name='pointSegment' Data='M 450,350 L 460,350' Stroke='Red' StrokeThickness='10'/>"
            L"  <Path x:Name='zeroRadiusArc' Data='M 50,400 A 0,0 0 0 1 150,400' Stroke='Red' StrokeThickness='10'/>"
            L"</Canvas>").c_str())));
        thin = safe_cast<Path^>(root->FindName(L"thin"));
        thinCurved = safe_cast<Path^>(root->FindName(L"thinCurved"));
        tinyDashes = safe_cast<Path^>(root->FindName(L"tinyDashes"));
        point = safe_cast<Path^>(root->FindName(L"point"));
        pointSegment = safe_cast<Path^>(root->FindName(L"pointSegment"));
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

        // Dashes much shorter than the tolerance leave no gaps: points at several fractions of a dash period apart all hit.
        for (double x : { 60.0, 120.0, 200.0, 280.0, 340.0 })
        {
            for (double fraction : { 0.0, 0.025, 0.05, 0.075 })
            {
                checker.Expect(IsPointHit(root, tinyDashes, static_cast<float>(x + fraction), 250), true, DescribePoint(L"tiny dashes, on the line", x + fraction, 250));
            }
            checker.Expect(IsPointHit(root, tinyDashes, static_cast<float>(x), 265), false, DescribePoint(L"tiny dashes, 15 from the line", x, 265));
        }

        // A figure with a single point has no stroke, while a figure with one short segment and the same pen is hit.
        checker.Expect(IsPointHit(root, point, 450, 250), false, L"single point figure");
        checker.Expect(IsPointHit(root, pointSegment, 455, 350), true, L"single short segment figure");

        // An arc with a zero radius is drawn as a straight line from its start to its end.
        checker.Expect(IsPointHit(root, zeroRadiusArc, 100, 400), true, L"zero radius arc, middle");
        checker.Expect(IsPointHit(root, zeroRadiusArc, 60, 400), true, L"zero radius arc, near the start");
        checker.Expect(IsPointHit(root, zeroRadiusArc, 100, 407), false, L"zero radius arc, 7 from the line");
    });
    checker.Verify(36);
}

void StrokeHitTestCoverageIntegrationTests::VerifyFourEntryDashArrayAndNegligibleDashOffsetsStrokeHitTestFollowDashPattern()
{
    TestCleanupWrapper cleanup;
    const double thickness = 10;
    const double radius = thickness / 2;
    const double x0 = 50;

    struct Line
    {
        const wchar_t* name;
        std::vector<double> units;   // dash lengths in units of the thickness, as in StrokeDashArray
        double offset;               // StrokeDashOffset, in units of the thickness
        double y;
        double length;
        Path^ shape;
    };
    // An offset of -1e-9 is a negligible shift: the dashes lie as with no offset.
    std::vector<Line> lines = {
        { L"dashes {2,2,4,4}", { 2, 2, 4, 4 }, 0, 60, 480, nullptr },
        { L"dashes {1,1}, offset -1e-9", { 1, 1 }, -1e-9, 140, 400, nullptr },
        { L"dashes {2,2}, offset -1e-9", { 2, 2 }, -1e-9, 220, 400, nullptr },
        { L"dashes {2,2,4,4}, offset -1e-9", { 2, 2, 4, 4 }, -1e-9, 300, 480, nullptr },
    };

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& line : lines)
        {
            line.shape = PolylinePath({ { x0, line.y }, { x0 + line.length, line.y } }, false);
            line.shape->StrokeThickness = thickness;
            line.shape->StrokeDashArray = DashesFrom(line.units);
            line.shape->StrokeDashOffset = line.offset;
            shapes.push_back(line.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : lines) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& line : lines)
        {
            std::vector<double> pattern;
            for (double units : line.units) { pattern.push_back(units * thickness); }
            for (const auto& interval : DashIntervals(line.length, pattern))
            {
                if (interval.end - interval.begin < 10)
                {
                    continue;
                }
                const double x = x0 + (interval.begin + interval.end) / 2;
                const std::wstring what = std::wstring(line.name) + (interval.dash ? L", dash center" : L", gap center");
                checker.Expect(IsPointHit(root, line.shape, static_cast<float>(x), static_cast<float>(line.y)), interval.dash, DescribePoint(what.c_str(), x, line.y));
                if (interval.dash)
                {
                    checker.Expect(IsPointHit(root, line.shape, static_cast<float>(x), static_cast<float>(line.y + radius + 3)), false, DescribePoint((what + L", beside the pen").c_str(), x, line.y + radius + 3));
                }
            }
        }
    });
    checker.Verify(138);
}

void StrokeHitTestCoverageIntegrationTests::VerifyDashCapsAtTheClosingPointOfDashedClosedFiguresStrokeHitTest()
{
    TestCleanupWrapper cleanup;
    const double thickness = 10;   // radius 5; the dash array {1, 4} gives 10 on and 40 off: a period of 50.

    // A rectangle of 120x100 (perimeter 440) that starts and ends at its top left corner, the closing point. Without an offset the
    // pattern ends in a gap there (440 = 8 periods + 40) and starts with a dash; with an offset of 1.5 (15) it starts in a
    // gap and the last dash ends at the closing point (440 + 15 = 9 periods + 5).
    struct Figure
    {
        const wchar_t* name;
        bool round;
        double offset;
        Pt corner;
        Path^ shape;
    };
    std::vector<Figure> figures = {
        { L"Round caps, starting with a dash and ending in a gap", true, 0, { 100, 100 }, nullptr },
        { L"Flat caps, starting with a dash and ending in a gap", false, 0, { 400, 100 }, nullptr },
        { L"Round caps, starting in a gap and ending in a dash", true, 1.5, { 100, 300 }, nullptr },
        { L"Flat caps, starting in a gap and ending in a dash", false, 1.5, { 400, 300 }, nullptr },
    };

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& figure : figures)
        {
            const Pt c = figure.corner;
            figure.shape = PolylinePath({ c, c + Pt{ 120, 0 }, c + Pt{ 120, 100 }, c + Pt{ 0, 100 } }, true);
            figure.shape->StrokeThickness = thickness;
            figure.shape->StrokeDashArray = Dashes({ 1, 4 });
            figure.shape->StrokeDashOffset = figure.offset;
            figure.shape->StrokeDashCap = figure.round ? PenLineCap::Round : PenLineCap::Flat;
            shapes.push_back(figure.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : figures) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

    HitChecker checker;
    RunOnUIThread([&]()
    {
        for (const auto& figure : figures)
        {
            auto hit = [&](double dx, double dy) { return IsPointHit(root, figure.shape, static_cast<float>(figure.corner.x + dx), static_cast<float>(figure.corner.y + dy)); };
            auto expect = [&](double dx, double dy, bool expected, const wchar_t* what)
            {
                checker.Expect(hit(dx, dy), expected, DescribePoint((std::wstring(figure.name) + L", " + what).c_str(), dx, dy));
            };
            if (figure.offset == 0)
            {
                // The first dash covers [0, 10] of the top edge; the last dash of the left edge ends 30 before the closing point.
                expect(5, 0, true, L"first dash");
                expect(25, 0, false, L"gap after the first dash");
                expect(0, 35, true, L"last dash");
                expect(0, 15, false, L"gap before the closing point");
                // The dash cap behind the first dash, around the closing point, is round or absent.
                expect(-3, 0, figure.round, L"behind the first dash");
                expect(-2, -2, figure.round, L"behind the first dash, above");
                expect(-2, 2, figure.round, L"behind the first dash, below");
                expect(-6.5, 0, false, L"beyond the radius behind the first dash");
            }
            else
            {
                // The first gap covers [0, 35] of the top edge, the last dash [435, 440] of the left edge ends at the closing point.
                expect(20, 0, false, L"first gap");
                expect(40, 0, true, L"first dash");
                // The dash cap at the end of the last dash, above the closing point, is round or absent.
                // PRODUCT CONCERN: the Round cap here is not filled: only a thin diagonal of it hits, so (1, -3) misses although it is
                // within the pen radius of the end of the dash. A Flat dash also hits the square to the upper left of the closing
                // point, where the join with the first edge is drawn although that edge starts with a gap. The widened outline of the
                // last dash at the closing point (CDasher::EndStrokeClosed ending a dash that began in a gap) should be the dash
                // up to the closing point with its dash cap; once fixed, assert the half circle above the point for Round (for example
                // (1, -3) and (-2, -3)) and nothing above it for Flat.
                expect(3, -2, figure.round, L"beyond the end of the last dash");
                expect(0, -6.5, false, L"beyond the radius above the end of the last dash");
            }
        }
    });
    checker.Verify(24);
}

void StrokeHitTestCoverageIntegrationTests::VerifyHugePenStrokeHitTestSurvivesTooShortLegsAndNearHairpins()
{
    TestCleanupWrapper cleanup;

    // The pen of 200000 is far wider than the window; the paths are invisible, but hit testing still works. A leg of 0.05
    // is shorter than a millionth of the pen radius, so no direction of the pen can be worked out from it.
    struct Case
    {
        const wchar_t* name;
        std::vector<Pt> corners;
        double thickness;
        double miterLimit;
        Path^ shape;
    };
    std::vector<Case> cases = {
        { L"short last leg", { { 300, 300 }, { 400, 300 }, { 400, 300.05 } }, 200000, 10, nullptr },
        { L"long last leg", { { 300, 300 }, { 400, 300 }, { 400, 400 } }, 200000, 10, nullptr },
        // The path turns by almost 180 degrees (0.002 over 10) with a pen of 4000: no miter point can be found for the corner.
        { L"almost hairpin", { { 600, 300 }, { 610, 300 }, { 600, 300.002 } }, 4000, 1, nullptr },
    };

    std::vector<Path^> shapes;
    RunOnUIThread([&]()
    {
        for (auto& c : cases)
        {
            c.shape = PolylinePath(c.corners, false);
            c.shape->StrokeThickness = c.thickness;
            c.shape->StrokeLineJoin = PenLineJoin::Miter;
            c.shape->StrokeMiterLimit = c.miterLimit;
            c.shape->Opacity = 0;
            shapes.push_back(c.shape);
        }
    });
    Canvas^ root = ShowShapes(shapes);
    auto release = wil::scope_exit([&]()
    {
        // The cases hold handles of the shapes too; the shapes vector keeps them alive until they are released on the UI thread.
        for (auto& item : cases) { item.shape = nullptr; }
        ReleaseShapes(root, shapes);
    });

    HitChecker checker;
    RunOnUIThread([&]()
    {
        auto hit = [&](const Case& c, double x, double y) { return IsPointHit(root, c.shape, static_cast<float>(x), static_cast<float>(y)); };

        // The first leg is widened to a band of the pen width: far above and below it inside the leg, nothing before it.
        for (const Case* c : { &cases[0], &cases[1] })
        {
            checker.Expect(hit(*c, 350, 100), true, DescribePoint((std::wstring(c->name) + L", above the first leg").c_str(), 350, 100));
            checker.Expect(hit(*c, 350, 500), true, DescribePoint((std::wstring(c->name) + L", below the first leg").c_str(), 350, 500));
        }
        // Left of the start of the first leg nothing is hit while the last leg is too short to be widened (a long vertical
        // last leg would be widened over this point).
        checker.Expect(hit(cases[0], 250, 310), false, L"short last leg, before the start of the first leg");
        // The last leg is widened in the long case, but is too short to reach this point in the other one.
        checker.Expect(hit(cases[1], 450, 350), true, L"long last leg, beside the last leg");
        checker.Expect(hit(cases[1], 450, 450), false, L"long last leg, beyond the end of the last leg");
        checker.Expect(hit(cases[0], 450, 350), false, L"short last leg, where a long last leg would be");

        // The legs of the near hairpin cover the width of the pen at the segment, between the flat caps of its ends.
        const Case& hairpin = cases[2];
        for (double y : { 100.0, 300.0, 500.0 })
        {
            checker.Expect(hit(hairpin, 605, y), true, DescribePoint(L"almost hairpin, between the caps", 605, y));
        }
        // The miter cannot reach its point within the limit of 1, so it is clipped: it reaches 1 pen radius (2000) beyond the corner.
        checker.Expect(hit(hairpin, 615, 300), true, L"almost hairpin, beyond the corner");
        checker.Expect(hit(hairpin, 780, 100), true, L"almost hairpin, far beyond the corner, off the line");
        checker.Expect(hit(hairpin, 595, 300), false, L"almost hairpin, beyond the end cap");
    });
    checker.Verify(14);
}

} } } } } }
