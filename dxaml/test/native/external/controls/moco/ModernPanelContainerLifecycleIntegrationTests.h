// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MoCo {

    class ModernPanelContainerLifecycleIntegrationTests : public WEX::TestClass<ModernPanelContainerLifecycleIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ModernPanelContainerLifecycleIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ResetRegeneratesFocusedItemContainerAtNewIndex)
            TEST_METHOD_PROPERTY(L"Description", L"A reset keeps the focused item's container tracked at the item's new index (app-chosen container via ChoosingItemContainer), and a reset right after a pending insert keeps the first visible item at its pixel position.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PendingInsertInsideRealizedRangeResolvesAfterLayout)
            TEST_METHOD_PROPERTY(L"Description", L"Items inserted or replaced inside the realized range before layout resolve after layout: lookups stay consistent and a pending ScrollIntoView brings the new or replacement item into view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateSelectorContainersKeepSelectedTemplateAcrossRecycling)
            TEST_METHOD_PROPERTY(L"Description", L"With an ItemTemplateSelector every realized container shows the template the selector chose for its item, including app-supplied containers and containers recycled across templates.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HorizontalItemsStackPanelWithoutScrollViewerArrangesAllItems)
            TEST_METHOD_PROPERTY(L"Description", L"A horizontal ItemsStackPanel in an ItemsControl without a ScrollViewer realizes and arranges every item left to right; in a Popup (no ScrollViewer ancestor) its containers fill the panel's height.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContainerFromItemReturnsFirstRealizedContainerOfItem)
            TEST_METHOD_PROPERTY(L"Description", L"ContainerFromItem returns the container of the first realized index holding the item, for reference items (including a duplicated item), items that are their own containers and boxed values, before and after layout following removal, replacement, insertion, moves, recycling and ItemsSource replacement, and after a container is shown again at the same realized index for another item.")
        END_TEST_METHOD()
    };

} } } } } }
