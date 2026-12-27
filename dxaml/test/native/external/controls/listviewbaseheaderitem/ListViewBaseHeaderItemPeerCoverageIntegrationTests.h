// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseHeaderItem {

    class ListViewBaseHeaderItemPeerCoverageIntegrationTests : public WEX::TestClass<ListViewBaseHeaderItemPeerCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ListViewBaseHeaderItemPeerCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(AppDerivedHeaderItemPeerUsesBaseBehavior)
            TEST_METHOD_PROPERTY(L"Description", L"An app peer derived from ListViewBaseHeaderItemAutomationPeer keeps its owner, reports the base class name, Group type, set position and bounds, exposes no Selection/Invoke pattern, and rejects a null owner.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderPeerChildrenRequestedBeforeListPeerCreatesItemPeers)
            TEST_METHOD_PROPERTY(L"Description", L"A group header peer queried before the list peer returns the header content plus the group's item peers in order, and the list peer later reuses the same item peer objects.")
        END_TEST_METHOD()
    };

} } } } } }