// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    // MenuFlyoutPresenter, MenuFlyoutSubItem and MenuFlyoutItemBaseCollection behaviors not reached by the existing MenuFlyout suites.
    class MenuFlyoutPresenterCoverageIntegrationTests : public WEX::TestClass<MenuFlyoutPresenterCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(MenuFlyoutPresenterCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPresenterNameFromLateFlyoutNameAndInvalidItemsSource)
            TEST_METHOD_PROPERTY(L"Description", L"A MenuFlyout named only after its presenter was created reports its current AutomationProperties.Name through the presenter peer, and a standalone MenuFlyoutPresenter accepts an arbitrary Object vector ItemsSource as well as MenuFlyout.Items.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySubItemCloseSubMenuTreeAndDisabledState)
            TEST_METHOD_PROPERTY(L"Description", L"ISubMenuOwner.CloseSubMenuTree on a MenuFlyoutSubItem closes the sub menus below it and nothing above it, and a disabled sub item shows the Disabled state and is skipped by keyboard navigation.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHoverBackFromNestedSubMenuClosesChain)
            TEST_METHOD_PROPERTY(L"Description", L"Hovering a plain item next to an open nested sub item closes the nested menu after the delay, coming back to that item from the nested menu keeps it open, and hovering a plain item of the main menu closes the whole chain while the MenuFlyout stays open.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemsSetAtRemoveAtEndAndInspectableIteration)
            TEST_METHOD_PROPERTY(L"Description", L"SetAt and RemoveAtEnd on an open MenuFlyout's Items and on a MenuFlyoutSubItem's Items update the collections and the open menu, the collection and its iterator also work as IIterable/IIterator of Object, and markup rejects a non-menu item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyArrowKeysOnFocusedPresenterAndCanceledItemPress)
            TEST_METHOD_PROPERTY(L"Description", L"Up and Down on a focused MenuFlyoutPresenter whose only item is disabled are handled by the presenter and keep the menu open, and pressing Down while Space is held on an item cancels that item's press: focus moves to the next item and releasing Space invokes nothing.")
        END_TEST_METHOD()
    };

} } } } } }
