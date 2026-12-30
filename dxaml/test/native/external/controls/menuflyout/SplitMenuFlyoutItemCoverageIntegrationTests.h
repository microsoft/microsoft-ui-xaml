// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    // SplitMenuFlyoutItem template parts, keyboard activation and sub-menu lifecycle.
    class SplitMenuFlyoutItemCoverageIntegrationTests : public WEX::TestClass<SplitMenuFlyoutItemCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SplitMenuFlyoutItemCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySplitMenuFlyoutItemTemplatePartsAutomationAndRetemplate)
            TEST_METHOD_PROPERTY(L"Description", L"Custom-template part names are promoted to the item and kept; re-templating detaches the old parts, forwards the item peer's events source and keeps the secondary name in sync with the item name.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySplitMenuFlyoutItemKeyUpActivatesFocusedPart)
            TEST_METHOD_PROPERTY(L"Description", L"The item ignores an already handled KeyUp (handled by the app on the part, or by a derived item's OnKeyUp before it calls the base); when its parts leave Enter/Space unhandled, the item's KeyUp opens the sub menu from the secondary part and invokes the item from the primary part, marking that KeyUp handled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySplitMenuFlyoutItemMouseSubMenuToggleCloseTreeAndPrimaryPress)
            TEST_METHOD_PROPERTY(L"Description", L"Clicking the secondary part toggles the sub menu, CloseSubMenuTree closes the nested sub menus while the menu stays open, and pressing the primary part shows PrimaryPressed before invoking the item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySplitMenuFlyoutItemLoneEnterKeyUpOnPointerFocusedItemDoesNotInvoke)
            TEST_METHOD_PROPERTY(L"Description", L"Pointer focus on the item itself is not redirected to a part; a lone Enter key-up on the focused item (no matching key-down, so the item is not pressed) reaches the tree but neither invokes the item nor opens its sub menu; the menu stays open and the item keeps focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySplitMenuFlyoutItemLongNameSecondaryButtonAutomationName)
            TEST_METHOD_PROPERTY(L"Description", L"SplitMenuFlyoutItem formats the secondary button automation name dynamically when Text or AutomationProperties.Name exceeds 1024 characters, without failing or crashing.")
        END_TEST_METHOD()
    };

} } } } } }