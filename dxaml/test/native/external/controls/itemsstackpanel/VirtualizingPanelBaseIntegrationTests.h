// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsStackPanel {

    class VirtualizingPanelBaseIntegrationTests : public WEX::TestClass<VirtualizingPanelBaseIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(VirtualizingPanelBaseIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDerivedCarouselPanelBaseBringIndexIntoViewIsNoOp)
            TEST_METHOD_PROPERTY(L"Description", L"For a CarouselPanel subclass hosting a ComboBox's items, the base VirtualizingPanel.BringIndexIntoView neither scrolls nor realizes the requested (or an out-of-range) item, while scrolling there does realize it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyReplacedItemsPanelIgnoresLaterItemChanges)
            TEST_METHOD_PROPERTY(L"Description", L"After an ItemsControl replaces its VirtualizingStackPanel items panel, a later item change is realized only by the new panel; the old panel stays empty and is no longer the items host.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDerivedCarouselPanelInComboBoxReceivesItemChanges)
            TEST_METHOD_PROPERTY(L"Description", L"A CarouselPanel subclass hosting a ComboBox's items receives OnItemsChanged for each insert/remove with the item position and count, and OnClearChildren plus a Reset when the items source is replaced.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCarouselPanelMeasuresAgainAfterItemMeasureFails)
            TEST_METHOD_PROPERTY(L"Description", L"After an item's measure throws during a CarouselPanel measure, the next measure of the panel succeeds instead of failing with E_UNEXPECTED from a generator left started (#13130).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCustomVirtualizingPanelSubclassDetachedBehavior)
            TEST_METHOD_PROPERTY(L"Description", L"An external VirtualizingPanel subclass can be constructed directly, returns null for ItemContainerGenerator when detached, and dispatches BringIndexIntoViewPublic to its BringIndexIntoView override.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCustomVirtualizingPanelHostsItemsAndVirtualizes)
            TEST_METHOD_PROPERTY(L"Description", L"An external VirtualizingPanel subclass hosted in an ItemsControl virtualizes items using ItemContainerGenerator and AddInternalChild/InsertInternalChild/RemoveInternalChildRange, and handles BringIndexIntoViewPublic.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCustomVirtualizingPanelReceivesItemChangesAndClearChildren)
            TEST_METHOD_PROPERTY(L"Description", L"An external VirtualizingPanel subclass hosted in an ItemsControl receives OnItemsChanged for insert/remove/reset and OnClearChildren on reset and ItemsPanel replacement.")
        END_TEST_METHOD()
    };

} } } } } }