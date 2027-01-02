// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

        // Keyboard caret navigation in TextBlock, RichTextBlock and linked RichTextBlockOverflow elements while
        // caret browsing is on (the mode F7 toggles). Every method turns caret browsing off again on exit.
        class TextCaretNavigationIntegrationTests : public WEX::TestClass<TextCaretNavigationIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(TextCaretNavigationIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(VerifyCtrlArrowMovesCaretByWordAndAcrossLineBreaks)
                TEST_METHOD_PROPERTY(L"Description", L"Ctrl+Right/Ctrl+Left move the caret of a selectable TextBlock from word start to word start across explicit line breaks and stop at the content edges; Shift+Ctrl+Right selects the word.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyCtrlEndAndCtrlHomeReachContentEdgesAcrossOverflowChain)
                TEST_METHOD_PROPERTY(L"Description", L"Ctrl+End/Ctrl+Home move the caret to the end/start of the whole content for a TextBlock, a RichTextBlock and a RichTextBlock linked to two overflows, also when the caret is shown in an overflow.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyUpDownKeepCaretWhenTargetLineIsNotDisplayed)
                TEST_METHOD_PROPERTY(L"Description", L"Up/Down keep the caret column across a RichTextBlock and its overflows and leave the caret in place when the target line is not displayed by any element, also when that line is the wrapped continuation of a displayed paragraph (RichTextBlock overflow chain, TextBlock with MaxLines).")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyCaretStopsAtInlineObjects)
                TEST_METHOD_PROPERTY(L"Description", L"In a RichTextBlock, Left/Right, Shift+Left/Right and Ctrl+Left/Right count an inline object as one character and as a word of its own, at the start, between letters, at the end, next to another object, inside a Bold, next to a paragraph break or a LineBreak, and from between an object's two tags; Ctrl+Left moves from the start of a paragraph into the previous one, also over an emptied paragraph; plain text stops don't change.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyCaretStaysInDisplayedTextNextToInlineObjects)
                TEST_METHOD_PROPERTY(L"Description", L"When MaxLines hides the text after an inline object, or the object itself, Right, Ctrl+Right and Ctrl+End don't leave the displayed text, and with Shift they don't select the hidden text, as next to plain text. From the end of the displayed text, Left and Ctrl+Left stop before the object. Text that a RichTextBlockOverflow displays stays reachable.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyCaretPassesObjectFromParagraphStart)
                TEST_METHOD_PROPERTY(L"Description", L"From the start of a paragraph that begins with an inline object, inside a Bold or not, Right goes past the object and Ctrl+Right past the object and the whitespace after it, wherever at the start the caret was placed.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyRightArrowTreatsCrLfInClusteredLineAsOneStep)
                TEST_METHOD_PROPERTY(L"Description", L"Right/Left move the caret over each accent cluster and over a CR LF line break in one step, and Down/Up move between the lines of a CR LF line break and of a LineBreak element.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } }
} } } }
