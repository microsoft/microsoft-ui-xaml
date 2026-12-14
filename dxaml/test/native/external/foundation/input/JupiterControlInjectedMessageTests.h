// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

//
// Window messages that a desktop Xaml host delivers to Xaml's main control (key up, focus-cue state, paint, capture
// change, context menu). Desktop input reaches Xaml through the content island, so these tests deliver the messages with the
// IXamlTestHooks::InjectWindowMessage test hook, which also reports whether Xaml handled each message. A right-button
// press outside a light-dismiss popup is checked next to the context menu cases with real mouse input.
//
class JupiterControlInjectedMessageTests : public WEX::TestClass<JupiterControlInjectedMessageTests>
{
public:
    BEGIN_TEST_CLASS(JupiterControlInjectedMessageTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(InjectedKeyAndCaptureMessagesRouteThroughJupiterControl)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that injected key-down and key-up window messages raise the focused element's key events with the key status from lParam and report the events' Handled flag, that a key-down message without a virtual key is ignored, and that WM_CAPTURECHANGED is reported unhandled without raising events.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(InjectedUpdateUIStateAndPaintMessagesAreProcessed)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that WM_UPDATEUISTATE updates the last input device only when the hide-focus flag is part of the change (clear means keyboard, set means none) and is reported unhandled, and that WM_PAINT is reported handled and leaves rendering and layout working.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(InjectedContextMenuRaisesRightTappedAtFocusedElement)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that WM_CONTEXTMENU raises a mouse RightTapped on the focused element at its center that bubbles unless an app handler handles it, that the message is reported handled either way (the content root handles an unhandled mouse RightTapped), and that a focused Hyperlink, which is not a UIElement, is the source at the root origin.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(InjectedContextMenuWithoutFocusTargetsPublicRoot)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that WM_CONTEXTMENU without a focused element raises a mouse RightTapped on the window content at its center and is reported handled.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(RightPressOutsideLightDismissEditableComboBoxClosesDropDown)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that a right-button press on an element outside an open editable ComboBox drop-down reaches that element and leaves the drop-down open with the stock template, and that once the template's Popup is made light-dismiss (with the ComboBox's own outside-press catcher not hit-testable) the same press still reaches the element and closes the drop-down.")
    END_TEST_METHOD()
};

}
