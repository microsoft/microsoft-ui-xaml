// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Grid {

    class GridLengthHelperIntegrationTests : public WEX::TestClass<GridLengthHelperIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(GridLengthHelperIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyEqualsComparesUnitTypeAndValue)
            TEST_METHOD_PROPERTY(L"Description", L"GridLengthHelper.Equals requires the same unit type and, except for Auto, the same value; it is symmetric.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIsAbsoluteIsAutoIsStarClassifyUnitType)
            TEST_METHOD_PROPERTY(L"Description", L"GridLengthHelper.GetIsAbsolute/GetIsAuto/GetIsStar report the unit type independently of the value.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGridLengthHelperAbiNullOutParams)
            TEST_METHOD_PROPERTY(L"Description", L"The raw IGridLengthHelperStatics methods reject a null result pointer with E_POINTER and otherwise match the projection.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
