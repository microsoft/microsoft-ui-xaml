// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace VirtualizingStackPanel {

    // Validates VirtualizingStackPanel's IScrollSnapPointsInfo snap points and change notifications.
    class VirtualizingStackPanelSnapPointNotificationIntegrationTests : public WEX::TestClass<VirtualizingStackPanelSnapPointNotificationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(VirtualizingStackPanelSnapPointNotificationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(IrregularSnapPointsAlignmentAndRegularGuard)
            TEST_METHOD_PROPERTY(L"Description", L"A horizontal VirtualizingStackPanel reports one irregular snap point per item at its near edge, center or far edge (offset by the panel's leading margin except for the first near point), none for the other orientation, and rejects irregular queries while AreScrollSnapPointsRegular is true.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SnapPointsChangedOnRegularityToggleAndResize)
            TEST_METHOD_PROPERTY(L"Description", L"VirtualizingStackPanel raises the snap-points-changed event of its orientation when item sizes, the item count or AreScrollSnapPointsRegular change, raises the old orientation's event when its Orientation flips, does not raise the other orientation's event, raises nothing without a change, keeps notifying the remaining handler after one of two handlers is removed, and raises nothing after all handlers are removed.")
        END_TEST_METHOD()
    };

} } } } } }
