// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    class ItemsControlPublicApiCoverageIntegrationTests : public WEX::TestClass<ItemsControlPublicApiCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemsControlPublicApiCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(MappingApisOnFreshAndForeignInputs)
            TEST_METHOD_PROPERTY(L"Description", L"The item/container mapping APIs of an ItemsControl whose Items were never accessed report 'not found' for foreign inputs (GroupHeaderContainerFromItemContainer returns no header container: null or a failure), and the static owner lookups return null for non-items-host elements and the owner for an items host.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NestedTemplateItemsPresenterResolvesItemsOwner)
            TEST_METHOD_PROPERTY(L"Description", L"An ItemsPresenter nested in the template of a templated child still hosts the ItemsControl's items, and GetItemsOwner of its panel returns that ItemsControl.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SubclassedItemsControlContainerOverrides)
            TEST_METHOD_PROPERTY(L"Description", L"App container overrides are honored: a Border container from GetContainerForItemOverride is left untouched by preparation, generated ContentPresenters for element items get the ItemTemplate and ItemTemplateSelector and lose both when cleared, and OnGroupStyleSelectorChanged receives old and new selectors.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ModernPanelItemsControlGroupHeadersAndCacheWindow)
            TEST_METHOD_PROPERTY(L"Description", L"A grouped ItemsControl with an ItemsStackPanel generates focusable ContentControl group headers with system focus visuals and, scrolled end to end, keeps its realized (cached) item range within the CacheLength window around the viewport and recycles the containers scrolled out of it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TabIntoVirtualizedModernPanelItemsControl)
            TEST_METHOD_PROPERTY(L"Description", L"Tab and Shift+Tab into a virtualized ItemsStackPanel ItemsControl with Local tab navigation focus the first and the last (initially unrealized) items, and an empty ItemsControl has no focusable element.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsEventsDropDisconnectedHandlers)
            TEST_METHOD_PROPERTY(L"Description", L"ContainerContentChanging and SelectionChanged handlers that report a disconnected delegate are removed after their first invocation while the remaining handlers keep receiving events.")
        END_TEST_METHOD()
    };

} } } } } }
