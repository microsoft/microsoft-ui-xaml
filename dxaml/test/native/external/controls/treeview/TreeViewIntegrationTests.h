// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TreeView {

class TreeViewIntegrationTests : public WEX::TestClass<TreeViewIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(TreeViewIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(RemoveAtEndRemovesLastChild)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies TreeViewNode.Children.RemoveAtEnd removes the last node.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ReplaceAllGivesChildrenToNodeWithoutChildren)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies TreeViewNode.Children.ReplaceAll replaces the children of a node with or without children.")
    END_TEST_METHOD()
};

// Runs in the test infrastructure's XAML host, which can read XAML's allocation counters.
class TreeViewNodeAllocationTests : public WEX::TestClass<TreeViewNodeAllocationTests>
{
public:
    BEGIN_TEST_CLASS(TreeViewNodeAllocationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(NodeMakesChildrenVectorOnFirstRead)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies a TreeViewNode makes its Children vector when Children is first read, not when the node is made.")
    END_TEST_METHOD()
};

} } } } } }
