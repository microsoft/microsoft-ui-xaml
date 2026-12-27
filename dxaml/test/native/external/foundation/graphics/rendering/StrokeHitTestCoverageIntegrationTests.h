// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class StrokeHitTestCoverageIntegrationTests : public WEX::TestClass<StrokeHitTestCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(StrokeHitTestCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyRoundJoinStrokeHitTestFollowsCircularArcAtCorners)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a polyline with Round line joins at 45, 60 and 80 degree turns hits the outside of the corner up to the pen radius around the corner point and misses beyond it, where a Miter join would still hit.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyStartAndEndLineCapsStrokeHitTestShapes)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a thick line with Flat, Round, Square and Triangle-start caps hits the cap area with the shape of each cap, independently for the two ends, and nothing beyond a Flat end. A Triangle end cap and a Triangle start cap next to a Round end are not checked (product concern: they hit test wrongly).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyDashCapsStrokeHitTestShapes)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a dashed line with Flat, Round and Square dash caps hits the cap area at the ends of each dash in the shape of the cap, hits the dash centers and misses the gap centers; with Triangle dash caps only the dash center is checked (product concern: the whole dashed line hit tests solid).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyHairpinJoinsStrokeHitTestExtents)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a polyline that turns back on itself (180 degrees) reaches no further than the vertex for a Bevel join, reaches the pen radius for a Round join and further, within the miter limit, for a Miter join.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyDashedClosedFiguresStrokeHitTestFollowsDashPattern)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing dashed rectangles with dash patterns that put the corners on a dash start, inside a dash and inside a gap, a dashed circle and a long dashed curve hits the centers of the dashes, misses the centers of the gaps and draws the corner joins only where a dash spans the corner.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyCurvedStrokeHitTestMatchesDistanceFromCurve)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing thick strokes of tight cubic and arc curves, bending either way and with the pen radius larger than the radius of curvature, hits exactly the points closer to the curve than half the thickness (away from the flat ends).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyCuspedLoopedAndSCurvedCubicStrokesHitTestMatchesDistanceFromCurve)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing thick strokes of cubics with a cusp, a loop, an S shape and a hook, in both traversal directions, hits exactly the points closer to the curve than half the thickness (away from the flat ends), also where the offset rails fold.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyTinyDashArrayHitTestFollowsTheScaledUpDashes)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a stroke whose dash array is below the minimum length finds the dash scaled up to its proportional share of the minimum (0.05 of 0.1) and the gap after it, within the pen width.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyTinyDashArrayIsScaledUpAndRendersHalfCovered)
        TEST_METHOD_PROPERTY(L"Description", L"A dash array whose total length is below the minimum is scaled up to it with its proportions, so a pattern of equal dashes and gaps renders at about half coverage along the whole stroke.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyThinAndDegenerateStrokesStrokeHitTest)
        TEST_METHOD_PROPERTY(L"Description", L"Strokes thinner than a hit-test tolerance and with dash patterns far shorter than it still hit along their path, a figure with a single point has no stroke, and an arc with a zero radius is drawn as a straight line.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyFourEntryDashArrayAndNegligibleDashOffsetsStrokeHitTestFollowDashPattern)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a line with a dash array of four entries, and lines whose dash offset is a negligible negative number, hits the centers of the dashes and misses the centers of the gaps and the points beside the pen, as the pattern without an offset.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyDashCapsAtTheClosingPointOfDashedClosedFiguresStrokeHitTest)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a dashed closed rectangle with a Round dash cap hits the cap area around the closing point where the pattern ends in a gap and starts with a dash (behind the first dash), and where it starts in a gap and ends in a dash (beyond the last dash), and a twin with Flat dash caps does not.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyHugePenStrokeHitTestSurvivesTooShortLegsAndNearHairpins)
        TEST_METHOD_PROPERTY(L"Description", L"Hit testing a stroke with a huge pen hits the band around the first leg when the last leg is too short for the pen, and the area of the long last leg only when that leg is long; a path that turns back by almost 180 degrees with a Miter join of limit 1 hits between the flat caps of its legs and, clipped at the miter limit, beyond the corner, and not beyond the end cap.")
    END_TEST_METHOD()
};

} } } } } }
