// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Button {

    class ButtonBaseCoverageIntegrationTests : public WEX::TestClass<ButtonBaseCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ButtonBaseCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(HoverClickModeIgnoresPointerPressAndRelease)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Button whose ClickMode is set to Hover through ButtonBase.ClickModeProperty clicks when the mouse enters it, leaves mouse presses and releases on it unhandled without clicking, and clicks again on the next entry; after switching to Release, presses and releases are handled and click.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OtherKeyCancelsSpacePress)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that pressing another key while Space is held on a focused Button releases its pressed state, so releasing Space does not click; a plain Space press still clicks.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SpaceTypedInInnerTextBoxDoesNotClick)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a space typed in a TextBox, PasswordBox or RichEditBox inside a Button or RepeatButton is entered as text and does not click the button, while Space on the button itself still clicks it.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EnterTypedInInnerTextBoxClicksOnlyWithoutAcceptsReturn)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Enter in a single-line TextBox inside a Button clicks the Button, and that Enter in a TextBox with AcceptsReturn adds a line and does not click.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SpacePressStartedOnButtonEndsInInnerTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Space press that starts on a Button still clicks and releases it when focus moves to a TextBox inside the Button before the key goes up.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }
