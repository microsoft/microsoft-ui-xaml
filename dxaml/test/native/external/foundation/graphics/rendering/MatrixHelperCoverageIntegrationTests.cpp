// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "MatrixHelperCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <GuardedUIThreadHelpers.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <vector>
#undef GetCurrentTime

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    using Common::Guarded::RunOnUIThread;
}

bool MatrixHelperCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool MatrixHelperCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool MatrixHelperCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void MatrixHelperCoverageIntegrationTests::VerifyMatrixHelperTransformMultipliesPointRowVectorByMatrix()
{
    TestCleanupWrapper cleanup;

    struct Case
    {
        const wchar_t* name;
        double m11, m12, m21, m22, dx, dy;
        float inX, inY;
        float outX, outY;   // by hand from x' = x*M11 + y*M21 + dx, y' = x*M12 + y*M22 + dy
    };
    const Case cases[] = {
        { L"identity", 1, 0, 0, 1, 0, 0, 3.5f, -2.25f, 3.5f, -2.25f },
        { L"translation of the origin", 1, 0, 0, 1, 11, 13, 0, 0, 11, 13 },
        { L"scale", 2, 0, 0, 3, 0, 0, 4, 5, 8, 15 },
        { L"scale and translation", 2, 0, 0, 3, 10, -20, 4, 5, 18, -5 },
        { L"asymmetric all elements", 2, 3, 5, 7, 11, 13, 1, 1, 18, 23 },
        { L"asymmetric, negative coordinates", 2, 3, 5, 7, 11, 13, 4, -2, 9, 11 },
        { L"shear in x only", 1, 0, 2, 1, 0, 0, 3, 4, 11, 4 },
        { L"shear in y only", 1, 2, 0, 1, 0, 0, 3, 4, 3, 10 },
        { L"quarter turn", 0, 1, -1, 0, 0, 0, 5, 2, -2, 5 },
        { L"mirror", -1, 0, 0, -1, 0, 0, 5, 2, -5, -2 },
        { L"singular matrix collapses onto a line", 1, 2, 2, 4, 1, 1, 3, 5, 14, 27 },
        { L"fractions", 0.5, 0.25, -0.5, 0.75, 0.125, -0.0625, 8, 4, 2.125, 4.9375 },
    };

    struct Result
    {
        wf::Point helper;
        wf::Point transform;
    };
    std::vector<Result> results;
    RunOnUIThread([&]()
    {
        for (const auto& c : cases)
        {
            Matrix matrix = MatrixHelper::FromElements(c.m11, c.m12, c.m21, c.m22, c.dx, c.dy);
            auto transform = ref new MatrixTransform();
            transform->Matrix = matrix;
            const wf::Point point(c.inX, c.inY);
            results.push_back({ MatrixHelper::Transform(matrix, point), transform->TransformPoint(point) });
        }
    });

    VERIFY_ARE_EQUAL(ARRAYSIZE(cases), results.size());
    for (size_t i = 0; i < ARRAYSIZE(cases); ++i)
    {
        const Case& c = cases[i];
        LOG_OUTPUT(L"Case: %s", c.name);
        VERIFY_ARE_EQUAL(c.outX, results[i].helper.X);
        VERIFY_ARE_EQUAL(c.outY, results[i].helper.Y);
        // The helper agrees with the matrix as the transform of an element sees it.
        VERIFY_IS_TRUE(std::fabs(results[i].transform.X - c.outX) < 1e-4f);
        VERIFY_IS_TRUE(std::fabs(results[i].transform.Y - c.outY) < 1e-4f);
    }

    // Transform takes the matrix by value: the matrix passed in is not changed.
    Matrix unchanged;
    RunOnUIThread([&]()
    {
        Matrix matrix = MatrixHelper::FromElements(2, 3, 5, 7, 11, 13);
        MatrixHelper::Transform(matrix, wf::Point(1, 1));
        unchanged = matrix;
    });
    VERIFY_ARE_EQUAL(2.0, unchanged.M11);
    VERIFY_ARE_EQUAL(3.0, unchanged.M12);
    VERIFY_ARE_EQUAL(5.0, unchanged.M21);
    VERIFY_ARE_EQUAL(7.0, unchanged.M22);
    VERIFY_ARE_EQUAL(11.0, unchanged.OffsetX);
    VERIFY_ARE_EQUAL(13.0, unchanged.OffsetY);
}

void MatrixHelperCoverageIntegrationTests::VerifyMatrixHelperGetIsIdentityComparesEveryElementExactly()
{
    TestCleanupWrapper cleanup;

    bool identityProperty = false;
    bool fromIdentityElements = false;
    bool negativeZeroOffsets = false;
    Matrix identityMatrix;
    std::vector<bool> deviating;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    // The identity elements in order M11, M12, M21, M22, OffsetX, OffsetY, each replaced in turn by a deviating value.
    const double identity[6] = { 1, 0, 0, 1, 0, 0 };
    const double deviations[] = { 1.5, 1e-12, nan, -1 };

    RunOnUIThread([&]()
    {
        identityMatrix = MatrixHelper::Identity;
        identityProperty = MatrixHelper::GetIsIdentity(identityMatrix);
        fromIdentityElements = MatrixHelper::GetIsIdentity(MatrixHelper::FromElements(1, 0, 0, 1, 0, 0));
        negativeZeroOffsets = MatrixHelper::GetIsIdentity(MatrixHelper::FromElements(1, -0.0, -0.0, 1, -0.0, -0.0));
        for (int element = 0; element < 6; ++element)
        {
            for (double deviation : deviations)
            {
                double values[6];
                std::copy(std::begin(identity), std::end(identity), std::begin(values));
                values[element] = deviation;
                deviating.push_back(MatrixHelper::GetIsIdentity(MatrixHelper::FromElements(values[0], values[1], values[2], values[3], values[4], values[5])));
            }
        }
    });

    VERIFY_ARE_EQUAL(1.0, identityMatrix.M11);
    VERIFY_ARE_EQUAL(0.0, identityMatrix.M12);
    VERIFY_ARE_EQUAL(0.0, identityMatrix.M21);
    VERIFY_ARE_EQUAL(1.0, identityMatrix.M22);
    VERIFY_ARE_EQUAL(0.0, identityMatrix.OffsetX);
    VERIFY_ARE_EQUAL(0.0, identityMatrix.OffsetY);
    VERIFY_IS_TRUE(identityProperty);
    VERIFY_IS_TRUE(fromIdentityElements);
    // -0 compares equal to 0.
    VERIFY_IS_TRUE(negativeZeroOffsets);

    VERIFY_ARE_EQUAL(static_cast<size_t>(6 * ARRAYSIZE(deviations)), deviating.size());
    for (size_t i = 0; i < deviating.size(); ++i)
    {
        const double deviation = deviations[i % ARRAYSIZE(deviations)];
        LOG_OUTPUT(L"Element %d deviation %g", static_cast<int>(i / ARRAYSIZE(deviations)), deviation);
        VERIFY_IS_FALSE(deviating[i]);
    }
}

} } } } } }
