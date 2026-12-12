// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class TextBoxBaseStateIntegrationTests : public WEX::TestClass<TextBoxBaseStateIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxBaseStateIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyEmptyParagraphDirectionFollowsKeyboardLanguage)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that WM_INPUTLANGCHANGE to a focused RichEditBox/TextBox makes an empty paragraph right-to-left for Hebrew and left-to-right for en-US (also for a RichEditBox with TextReadingOrder UseFlowDirection, and for a UseFlowDirection TextBox where '1 2' typed afterwards is ordered right-to-left or left-to-right), and leaves a RichEditBox paragraph with content unchanged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMaxLengthReachedRaisesActionAbortedNotification)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that typing past TextBox.MaxLength keeps the text at MaxLength and raises a UIA ActionAborted/MostRecent notification with activity id MaxCharacterCountReached, and that typing up to MaxLength raises none.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWindowMoveDismissesAccessKeysAndKeepsTextBoxState)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that WM_MOVE exits access key display mode (AccessKeyDisplayDismissed) while the focused TextBox keeps focus, text and its keyboard-made selection, and shows no selection grippers before or after the move.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTapOnProgrammaticallyFocusedTextBoxWithPreventKeyboardDisplay)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse click on a programmatically focused TextBox with PreventKeyboardDisplayOnProgrammaticFocus keeps focus and text, places the caret at the click and marks Tapped handled.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyContextMenuKeyOnEmptyReadOnlyTextBoxBubbles)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the Application key on an empty read-only TextBox raises no ContextMenuOpening and leaves KeyUp unhandled for the parent, while on an editable TextBox with a selection it raises ContextMenuOpening and handles KeyUp.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDeadCharMessageRaisesCharacterReceivedWithoutInsertingText)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that WM_DEADCHAR raises CharacterReceived without inserting text or raising TextChanged, and that a following WM_CHAR inserts exactly its character.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClickOnNonTabStopTextBoxKeepsFocusOnButton)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse click on a TextBox with IsTabStop=False raises no GotFocus on it, leaves it Unfocused with its text unchanged and keeps focus on the previously focused Button.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
