// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    class SizeHelperIntegrationTests : public WEX::TestClass<SizeHelperIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SizeHelperIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(SizeHelperFromDimensionsBuildsSizeAndRejectsNegativeDimensions)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that SizeHelper.FromDimensions returns a size with the given non-negative width and height (including zero and infinity) and rejects a negative width or height with E_INVALIDARG.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SizeHelperGetIsEmptyTreatsOnlyNegativeDimensionsAsEmpty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that SizeHelper.GetIsEmpty is true for SizeHelper.Empty and any size with a negative dimension, and false for zero-area and positive sizes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SizeHelperEqualsComparesFieldsAndTreatsEmptySizesAsEqual)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that SizeHelper.Equals compares width and height of non-empty sizes, treats any two empty sizes as equal and never equates an empty size with a non-empty one.")
        END_TEST_METHOD()
    };

} } } } } }
