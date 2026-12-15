// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class TextBoxUiaTextEventIntegrationTests : public WEX::TestClass<TextBoxUiaTextEventIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxUiaTextEventIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyTextAndSelectionChangesRaiseUiaTextPatternEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that with in-proc UIA Text TextChanged and TextSelectionChanged handlers registered on the window subtree, TextBox.Select raises TextSelectionChanged from the selected TextBox and setting Text raises TextChanged from the edited TextBox, each reported with the sender's AutomationId, and that every TextChanged comes from the edited TextBox and every TextSelectionChanged from the selected TextBox (checked after a later TextSelectionChanged has arrived).")
        END_TEST_METHOD()
    };

} } } } } }
