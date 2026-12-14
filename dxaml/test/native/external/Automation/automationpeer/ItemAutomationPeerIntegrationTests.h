// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    // Tests for ItemAutomationPeer, the automation peer of a data item in an ItemsControl.
    class ItemAutomationPeerIntegrationTests : public WEX::TestClass<ItemAutomationPeerIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ItemAutomationPeerIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyItemPeerWithoutContainerReportsElementNotAvailable)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an item peer whose item has no container reports UIA_E_ELEMENTNOTAVAILABLE or the documented defaults, while an item with a container does not.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemPeerVirtualizedItemPatternRealizeAndInterfaces)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the VirtualizedItem pattern, Realize, runtime class name, reported interfaces and dependency property storage of an ItemAutomationPeer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemPeerForwardsShowContextMenuAndPatternFallbackToContainerPeer)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an item peer forwards ShowContextMenu to its container peer and falls back to its own pattern when the container peer fails.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemPeerCultureWithLiveItemsControlPeer)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that GetCulture of an item peer without a container returns 0 while its ItemsControlAutomationPeer is alive.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemPeerCultureAfterItemsControlPeerReleased)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that GetCulture of an item peer reports UIA_E_ELEMENTNOTAVAILABLE after its ItemsControlAutomationPeer has been released.")
        END_TEST_METHOD()
    };

} } } } } }
