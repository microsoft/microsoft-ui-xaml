// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseHeaderItem {

    // ListViewHeaderItem group bounds (header peer), pointer capture loss and pointer focus visual states.
    class ListViewHeaderItemCoverageIntegrationTests : public WEX::TestClass<ListViewHeaderItemCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ListViewHeaderItemCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(HeaderPeerBoundingRectangleSpansItsGroup)
            TEST_METHOD_PROPERTY(L"Description", L"The bounding rectangle of a ListViewHeaderItem peer in a grouped ItemsStackPanel ListView spans the header and every item of its group and ends where the next group starts, for a three-item and a one-item group.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderPointerCaptureLostLeavesPressedState)
            TEST_METHOD_PROPERTY(L"Description", L"A header pressed with the mouse is in its Pressed state; when it loses the pointer capture while the button is still down it returns to Normal and PointerCaptureLost is raised once.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderFocusedByPointerUsesPointerFocusedState)
            TEST_METHOD_PROPERTY(L"Description", L"A header focused with FocusState.Pointer goes to PointerFocused, to Unfocused when focus moves away and to Focused for keyboard focus.")
        END_TEST_METHOD()
    };

} } } } } }
