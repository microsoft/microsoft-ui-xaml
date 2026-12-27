// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    // ToggleMenuFlyoutItem and MenuFlyoutItem automation peers, and MenuFlyout open/close animations.
    class MenuFlyoutCoverageIntegrationTests : public WEX::TestClass<MenuFlyoutCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(MenuFlyoutCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyToggleMenuFlyoutItemPeerToggleStateAndAcceleratorKey)
            TEST_METHOD_PROPERTY(L"Description", L"The ToggleMenuFlyoutItem peer reports On/Off from IsChecked, toggles the item (raising Click and closing the menu), offers only the Toggle pattern, and reports the trimmed KeyboardAcceleratorTextOverride unless AutomationProperties.AcceleratorKey is set.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDisabledMenuItemPeersRejectInvokeAndToggle)
            TEST_METHOD_PROPERTY(L"Description", L"Invoking a disabled MenuFlyoutItem or toggling a disabled ToggleMenuFlyoutItem through its peer fails with UIA_E_ELEMENTNOTENABLED without clicking, checking or closing; once enabled, toggling works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMenuFlyoutOpensWithoutOpenCloseAnimations)
            TEST_METHOD_PROPERTY(L"Description", L"A MenuFlyout with AreOpenCloseAnimationsEnabled=false opens and closes without giving its popup a child transition, while an animated MenuFlyout gets one.")
        END_TEST_METHOD()
    };

} } } } } }
