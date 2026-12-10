// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

//
// Keyboard input that is routed differently because of where focus is: inside a transiently shown text control
// flyout.
//
class KeyboardInputRoutingIntegrationTests : public WEX::TestClass<KeyboardInputRoutingIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(KeyboardInputRoutingIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(UnmodifiedKeyDismissesTransientTextControlFlyout)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that with focus inside a TextBox context flyout whose ShowMode is Transient, an unhandled unmodified key closes the flyout and refocuses the TextBox without typing into it, while a handled key (Down) and a modified key (Shift+A) leave it open.")
    END_TEST_METHOD()
};

}
