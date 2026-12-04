// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Tests for automation peers that host a native window (the HWND interop contract that WebView2's peer uses) and for
    // the runtime id property, seen through the in-proc UIA client.
    class UIAHwndInteropPeerIntegrationTests : public WEX::TestClass<UIAHwndInteropPeerIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(UIAHwndInteropPeerIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyInteropPeerProviderAnswersForTheElement)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the provider returned by an HWND interop peer answers provider options, patterns and properties of the peer's UIA element, with the peer's name as the fallback.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyChildWindowOfInteropPeerIsResolvedToThePeer)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a native child window claimed by an HWND interop peer is looked up through the peer tree when UIA reaches that window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRuntimeIdPropertyOfElementsThroughUia)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the RuntimeId property of a XAML element and of the XAML window root read through GetCurrentPropertyValue.")
        END_TEST_METHOD()
    };

} } } } } }
