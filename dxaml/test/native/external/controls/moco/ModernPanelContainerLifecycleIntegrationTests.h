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
    };

    // ItemsSource replacement with the ReuseItemContainersOnItemsSourceChange optional change on and off. XAML is
    // initialized for each test so that the PerfOptIn and XamlOptionalChanges test data apply.
    class ModernPanelItemsSourceReplacementIntegrationTests : public WEX::TestClass<ModernPanelItemsSourceReplacementIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ModernPanelItemsSourceReplacementIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ItemsSourceReplacementReusesRecycledContainers)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing ItemsSource with another source reuses the old containers when ReuseItemContainersOnItemsSourceChange or PerfOptIn is on, and creates new ones otherwise. Either way every realized container shows its new item unselected, and a smaller or null source leaves no extra panel children.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{ReuseItemContainersOnItemsSourceChange:true,ReuseItemContainersOnItemsSourceChange:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsSourceReplacementReusesGridViewContainers)
            TEST_METHOD_PROPERTY(L"Description", L"ItemsSourceReplacementReusesRecycledContainers for a GridView (ItemsWrapGrid).")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{ReuseItemContainersOnItemsSourceChange:true,ReuseItemContainersOnItemsSourceChange:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsSourceReplacementReusesContainersWithTemplateSelector)
            TEST_METHOD_PROPERTY(L"Description", L"With an ItemTemplateSelector that returns the same templates for the new source, replacing ItemsSource reuses the old containers when reuse is on (none otherwise), and every realized container shows its new item with the template the selector picks for it, including reused containers whose item needs the other template.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{ReuseItemContainersOnItemsSourceChange:true,ReuseItemContainersOnItemsSourceChange:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsSourceReplacementDoesNotReuseToolTipOwner)
            TEST_METHOD_PROPERTY(L"Description", L"A ToolTip opened on an element of an item (without focus) keeps that item's container from being reused: the container leaves the panel as it does without reuse, while the other containers are reused when reuse is on.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{ReuseItemContainersOnItemsSourceChange:true,ReuseItemContainersOnItemsSourceChange:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsSourceReplacementDropsFocusedAndRetemplatedContainers)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing ItemsSource still removes the focused container and containers with an implicit Hide animation from the panel, and the realized containers use an ItemTemplate set in the same tick or from a ContainerContentChanging handler during the replacement.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{ReuseItemContainersOnItemsSourceChange:true,ReuseItemContainersOnItemsSourceChange:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsSourceReplacementClosesPopupsOfItems)
            TEST_METHOD_PROPERTY(L"Description", L"A Flyout shown without taking focus, a MenuFlyout and an open Popup in the item template, each opened from an item, close when ItemsSource is replaced, and the containers that owned them are not reused.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{ReuseItemContainersOnItemsSourceChange:true,ReuseItemContainersOnItemsSourceChange:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsSourceReplacementLifecycleOfReusedContainers)
            TEST_METHOD_PROPERTY(L"Description", L"Containers reused for a new ItemsSource raise no Unloaded or Loaded and are offered to ChoosingItemContainer; without reuse the old containers are unloaded, new ones are loaded and ChoosingItemContainer is offered none.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{true,false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{ReuseItemContainersOnItemsSourceChange:true,ReuseItemContainersOnItemsSourceChange:false}")
        END_TEST_METHOD()
    };

} } } } } }
