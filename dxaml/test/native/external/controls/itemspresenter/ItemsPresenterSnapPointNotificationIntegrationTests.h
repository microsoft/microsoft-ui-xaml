// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsPresenter {

    // Validates ItemsPresenter's IScrollSnapPointsInfo implementation (header/footer/padding snap points and
    // change notifications) over StackPanel and ItemsWrapGrid items panels.
    class ItemsPresenterSnapPointNotificationIntegrationTests : public WEX::TestClass<ItemsPresenterSnapPointNotificationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsPresenterSnapPointNotificationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(IrregularHeaderFooterSnapPointsHonorAlignment)
            TEST_METHOD_PROPERTY(L"Description", L"For an irregular items panel, ItemsPresenter reports one snap point for the header, one per item and one for the footer, each at the center (Center) or far edge (Far) of that element in the presenter's coordinates, and none for the other orientation.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RegularPanelSnapPointQueriesThroughItemsPresenter)
            TEST_METHOD_PROPERTY(L"Description", L"ItemsPresenter forwards a regular panel's regular snap points when it adds no header/footer/padding and rejects irregular queries then; when its padding, header and footer match the item size of a modern panel it stays regular and moves the panel's offset by the leading (Near) or trailing (Far) padding; with a header of another size it reports irregular points: the header point, then points every item interval aligned to the items' near edges, centers or far edges (StackPanel and ItemsWrapGrid).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SnapPointsChangedRaisedOnRegularityAndSizeChanges)
            TEST_METHOD_PROPERTY(L"Description", L"ItemsPresenter raises the snap-points-changed event of its orientation (sender = presenter) when item sizes change or a header added/removed changes its regularity, raises exactly one event of the old orientation when the panel's orientation flips (also after the panel's own notification was consumed), never raises the other orientation's event, raises nothing without a change, keeps notifying the remaining handler after one of two handlers is removed, and raises nothing after all handlers are removed.")
        END_TEST_METHOD()
    };

} } } } } }
