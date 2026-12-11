// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class SwapChainBackgroundPanelTests : public WEX::TestClass<SwapChainBackgroundPanelTests>
{
public:
    BEGIN_TEST_CLASS(SwapChainBackgroundPanelTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\Microsoft.UI.Xaml.media.dxinterop.idl")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_CLASS_CLEANUP(ClassCleanup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(SetSwapChainAttachesReplacesAndClearsSwapChain)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that ISwapChainBackgroundPanelNative::SetSwapChain accepts composition swap chains with unspecified/ignore alpha, replaces them, and clears the content with null.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(SetSwapChainRejectsUnsupportedSwapChains)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that ISwapChainBackgroundPanelNative::SetSwapChain rejects premultiplied-alpha and non-IDXGISwapChain1 swap chains and keeps the current swap chain.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(SetSwapChainOffUIThreadFails)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that ISwapChainBackgroundPanelNative::SetSwapChain fails with RPC_E_WRONG_THREAD off the UI thread and leaves the panel unchanged.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(AcceptsPageWithoutParentAsParent)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that a SwapChainBackgroundPanel is accepted as the content of a Page that has no parent, and can be removed and added to another Page.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RejectsNonPageParents)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that a SwapChainBackgroundPanel cannot be added to a panel, a Border or a Page that has a parent, and stays out of the tree.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(PageWithLayoutPropertiesRejectsSwapChainBackgroundPanelChild)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that a Page with a layout property set rejects a SwapChainBackgroundPanel child and resets that property, then accepts the panel and rejects the layout properties from then on.")
    END_TEST_METHOD()
};

} } } } } }
