// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class MatrixHelperCoverageIntegrationTests : public WEX::TestClass<MatrixHelperCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(MatrixHelperCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyMatrixHelperTransformMultipliesPointRowVectorByMatrix)
        TEST_METHOD_PROPERTY(L"Description", L"MatrixHelper.Transform maps (x, y) to (x * M11 + y * M21 + OffsetX, x * M12 + y * M22 + OffsetY), the same as a MatrixTransform with the matrix, for scales, shears, rotations and translations.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyMatrixHelperGetIsIdentityComparesEveryElementExactly)
        TEST_METHOD_PROPERTY(L"Description", L"MatrixHelper.GetIsIdentity is true for the identity matrix and false when any one of the six elements deviates from it, however slightly or by NaN.")
    END_TEST_METHOD()
};

} } } } } }
