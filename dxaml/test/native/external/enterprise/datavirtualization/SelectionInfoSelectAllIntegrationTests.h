// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace DataVirtualization {

    // Validates Ctrl+A on a ListView whose items source implements ISelectionInfo: the ListView merges the source's
    // selected ranges to decide whether every item is already selected (deselect all) or not (select all).
    class SelectionInfoSelectAllIntegrationTests : public WEX::TestClass<SelectionInfoSelectAllIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SelectionInfoSelectAllIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(CtrlADeselectsAllWhenSelectedRangesCoverEveryItem)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+A deselects all items when the source's selected ranges (adjacent, overlapping, nested, out of order or bridging gaps) together cover every item exactly once merged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlASelectsAllWhenMergedRangesLeaveAGap)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+A selects all items when the merged selected ranges leave at least one item unselected (one-item gaps, a missing last item, an empty range).")
        END_TEST_METHOD()
    };

} } } } } }
