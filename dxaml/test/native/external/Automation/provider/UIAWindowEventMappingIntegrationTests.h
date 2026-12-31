// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    // Tests for how the XAML UIA window provider tracks UIA client event subscriptions and maps XAML automation events
    // to UIA events.
    class UIAWindowEventMappingIntegrationTests : public WEX::TestClass<UIAWindowEventMappingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(UIAWindowEventMappingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyAutomationEventsReachSubscribedUiaClients)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that subscribing a UIA client to an event makes ListenerExists report it, that the raised XAML event reaches the client with the matching UIA event id, and that unsubscribing stops both.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextEditAndNotificationEventsUseEventsSource)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that TextEdit TextChanged and Notification events raised on a peer with an EventsSource are reported for the EventsSource element, and that the TextEdit TextChanged subscription is reported by ListenerExists.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNotificationEventsFollowReassignedEventsSource)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that setting the same EventsSource twice keeps it (getter and the element notification events are reported for), that clearing it reports events for the raising element again, and that setting it again restores it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFocusChangedRaisedOnWindowForPageWithoutFocusableElement)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that loading a Page without a focusable element raises a UIA focus-changed event on the XAML window when a focus listener exists.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPropertyAndStructureChangedRaisedAsAutomationEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that raising the PropertyChanged and StructureChanged values of AutomationEvents through AutomationPeer.RaiseAutomationEvent while UIA clients are listening succeeds.")
        END_TEST_METHOD()
    };

} } } } } }
