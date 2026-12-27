// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class RichEditWindowlessSiteAutomationIntegrationTests : public WEX::TestClass<RichEditWindowlessSiteAutomationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichEditWindowlessSiteAutomationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // In-proc UIA client on a per-method island; see TextBoxAutomationIntegrationTests (DCPP: crash in Microsoft.UI.Input.dll!UIAutomationIslandForwarder::EnsureAutomationHostProvider).
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyWindowlessTextChildBoundsAndOffscreenFollowTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"The windowless RichEdit UIA child of a TextBox is a distinct element that reports exactly the TextBox's bounding rectangle, with its document text rectangles inside it, and its IsOffscreen follows the TextBox: false while visible, true (with an empty bounding rectangle like the TextBox's) after a ScrollViewer scrolls the TextBox out of view.")
        END_TEST_METHOD()
    };

} } } } } }
