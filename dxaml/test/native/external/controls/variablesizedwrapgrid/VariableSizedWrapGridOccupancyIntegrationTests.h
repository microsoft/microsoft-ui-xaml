// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace VariableSizedWrapGrid {

    // Validates the VariableSizedWrapGrid occupancy map through layout and GridView keyboard navigation.
    class VariableSizedWrapGridOccupancyIntegrationTests : public WEX::TestClass<VariableSizedWrapGridOccupancyIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(VariableSizedWrapGridOccupancyIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(GridViewArrowHomeEndInVerticalOccupancyMap)
            TEST_METHOD_PROPERTY(L"Description", L"In a GridView whose items panel is a vertical VariableSizedWrapGrid, arrow keys move focus to the spatially adjacent item (column-major layout), Down from the bottom row leaves focus in place, and Home/End move focus to the first/last item (the last item being in the top row of a partially filled last column).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OccupancyMapGrowsBlocksAndClampsSpans)
            TEST_METHOD_PROPERTY(L"Description", L"VariableSizedWrapGrid arranges every item of a long single-item-per-line layout at its line, and clamps row/column spans that exceed the available lines or items per line to the remaining cells.")
        END_TEST_METHOD()
    };

} } } } } }
