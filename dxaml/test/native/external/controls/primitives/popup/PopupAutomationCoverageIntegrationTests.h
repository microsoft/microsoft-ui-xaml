// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <UIAutomation.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Popup {

    // The window provider of the Popup automation peer and the light-dismiss element that the popup root exposes
    // to UI Automation while light-dismiss popups are open.
    class PopupAutomationCoverageIntegrationTests : public WEX::TestClass<PopupAutomationCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PopupAutomationCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // Same as PopupAutomationIntegrationTests: UIA island forwarder state must not leak between tests.
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPopupPeerWindowProviderTracksIsOpen)
            TEST_METHOD_PROPERTY(L"Description", L"The Popup automation peer's window provider reports IsModal, IsTopmost and InteractionState from IsOpen, is never maximizable or minimizable, stays in the Normal visual state, and offers no Invoke pattern.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPopupRootPeerInvokeClosesTopmostLightDismissPopup)
            TEST_METHOD_PROPERTY(L"Description", L"While light-dismiss popups are open, the popup root's automation peer is an invokable content element; each Invoke closes only the topmost light-dismiss popup; once none is open it no longer offers Invoke.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLightDismissElementFlowsToTopmostPopup)
            TEST_METHOD_PROPERTY(L"Description", L"Through UI Automation, the light-dismiss element's FlowsTo and FlowsFrom both contain exactly the topmost light-dismiss popup, and invoking the element closes that popup only.")
        END_TEST_METHOD()
    };

} } } } } } }
