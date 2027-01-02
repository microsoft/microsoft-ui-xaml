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

        BEGIN_TEST_METHOD(ListViewTemplateRootContainersStayWithTheirTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"ListView: when the selected templates are rooted in a ListViewItem, jumping between items of different templates never shows an item in a container built from another template (GitHub #2121).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GridViewTemplateRootContainersStayWithTheirTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"GridView: when the selected templates are rooted in a GridViewItem, jumping between items of different templates never shows an item in a container built from another template (GitHub #2121).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateRootContainersStayWithTheirTemplateAfterReset)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing a long list of A items with a short list of B items (template roots are ListViewItems) gives every B item a B container (GitHub #2121).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MixedTemplateRootAndPlainTemplatesKeepTheirContainers)
            TEST_METHOD_PROPERTY(L"Description", L"With one ListViewItem-rooted and one plain template, items of each template keep the right container and content while recycling (GitHub #2121).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateRootContainersForManyTemplatesStayBounded)
            TEST_METHOD_PROPERTY(L"Description", L"A selector that returns a new ListViewItem-rooted template on every call does not make the panel keep an unbounded number of recycled containers.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HorizontalItemsStackPanelWithoutScrollViewerArrangesAllItems)
            TEST_METHOD_PROPERTY(L"Description", L"A horizontal ItemsStackPanel in an ItemsControl without a ScrollViewer realizes and arranges every item left to right; in a Popup (no ScrollViewer ancestor) its containers fill the panel's height.")
        END_TEST_METHOD()
    };

} } } } } }
