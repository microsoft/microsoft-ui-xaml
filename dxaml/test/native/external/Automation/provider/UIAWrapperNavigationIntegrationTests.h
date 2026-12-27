// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Tests for UIA navigation, hit testing, focus and custom properties of XAML elements seen through the in-proc UIA client.
    class UIAWrapperNavigationIntegrationTests : public WEX::TestClass<UIAWrapperNavigationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(UIAWrapperNavigationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyLastChildNavigationThroughUia)
            TEST_METHOD_PROPERTY(L"Description", L"Validates last-child navigation of XAML elements with children, without children and with windowless text content.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextBoxChildrenWalkBackToFirstChild)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that walking a TextBox's children backwards from its last child ends at its first child.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPreventKeyboardDisplayCustomPropertyThroughUia)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the custom PreventKeyboardDisplayOnProgrammaticFocus UIA property for text boxes and other elements.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNonPeerResultsOfPointFocusAndParentQueries)
            TEST_METHOD_PROPERTY(L"Description", L"Validates hit testing, focus and parent navigation when app peers return objects that are neither peers nor UIA providers: the object is never reported as an element.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNativeFragmentResultsOfPointAndFocusQueries)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when an app peer reports a native UIA fragment (not a XAML peer) as its element at a point and as its focused element, XAML's window provider returns that fragment from ElementProviderFromPoint and GetFocus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNativeTextContentIsLastChildOfChildlessTextBoxPeer)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when a TextBox's app automation peer reports no children, UIA last-child navigation of the TextBox returns its windowless text provider, the same element as its first child.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRootPeerEventsSourceIsReturnedAsWindowChild)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the window's first and last child are reported through the EventsSource of a root peer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyChildWindowInsideXamlWindowIsReachableThroughUia)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a native child window hosted in the XAML window stays reachable for UIA clients.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRootLevelPeersNavigateAsSiblings)
            TEST_METHOD_PROPERTY(L"Description", L"Validates parent, previous and next sibling navigation between peers that have no parent peer (Buttons in a StackPanel that is the window content): they share one parent and walk to each other in order.")
        END_TEST_METHOD()
    };

} } } } } }
