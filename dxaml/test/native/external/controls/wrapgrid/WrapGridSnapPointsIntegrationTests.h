// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace WrapGrid {

    class WrapGridSnapPointsIntegrationTests : public WEX::TestClass<WrapGridSnapPointsIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(WrapGridSnapPointsIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyWrapGridSnapPointsChangedNotifications)
            TEST_METHOD_PROPERTY(L"Description", L"A WrapGrid items panel reports regular snap points equal to the item size along its scrolling direction and none across it, raises VerticalSnapPointsChanged/HorizontalSnapPointsChanged once per item size or Orientation change (from the WrapGrid, re-armed by querying the snap points), not for an unchanged size, and keeps notifying while any handler of the event remains.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWrapGridSnapPointsChangedWithoutScrollHost)
            TEST_METHOD_PROPERTY(L"Description", L"A WrapGrid items panel without a ScrollViewer whose VerticalSnapPointsChanged handler is attached before any snap point query raises no notification for a layout pass that keeps the item size, exactly one notification for the first item size change along its scrolling direction, and then reports the new regular snap point interval.")
        END_TEST_METHOD()
    };

} } } } } }
