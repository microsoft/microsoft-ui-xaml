// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBlock {

    // Word navigation in a TextBlock, and in a RichTextBlock and its overflow, which share the code: of the text pattern (UI
    // Automation TextUnit.Word), and with Ctrl+Left and Ctrl+Right in caret browsing.
    class TextBlockWordNavigationIntegrationTests : public WEX::TestClass<TextBlockWordNavigationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBlockWordNavigationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyUiaWordNavigationForNonSpacedLanguageAndPunctuation)
            TEST_METHOD_PROPERTY(L"Description", L"Walking the text pattern of a TextBlock by TextUnit.Word forward and backward visits the same words: in 'ab, cd' the comma is a word of its own (', ') for ja-JP, zh-CN, th-TH and ko and part of the first word ('ab, ') for en-US and kok; in 'x!' LF ' ?y' (en-US) the words are 'x!', the line break with the space, and '?y'.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUiaWordNavigationPassesSignsThatStandAlone)
            TEST_METHOD_PROPERTY(L"Description", L"In a TextBlock, a sign or a group of signs with spaces around it is a word of its own ('Rows & cells', 'a / / b'), also at the start or the end of the text, after leading spaces, after a line break and at the start of a Run. Walking by TextUnit.Word passes the same words forward and backward and ends, and expanding a range to a word at any character gives the word around that character, each time.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUiaWordNavigationPassesSignsInRichTextBlockAndOverflow)
            TEST_METHOD_PROPERTY(L"Description", L"In a RichTextBlock with several paragraphs, in the RichTextBlockOverflow that shows the rest of them, and next to an InlineUIContainer, walking by TextUnit.Word passes a sign that stands alone, a paragraph start and the object forward and backward, and ends.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWordNavigationAcrossElementEdges)
            TEST_METHOD_PROPERTY(L"Description", L"In a TextBlock whose text is in several Run and Bold elements, a sign behind a word belongs to that word also across the edge of an element, as in plain text, and a sign in front of a word stays a word of its own there. Walking by TextUnit.Word passes the same words forward and backward, and in caret browsing Ctrl+Right and Ctrl+Left stop where these words start and get to the end and the start of the text.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlArrowsStopAtSignsThatStandAlone)
            TEST_METHOD_PROPERTY(L"Description", L"In caret browsing, Ctrl+Right and Ctrl+Left stop at the same places in a TextBlock, a RichTextBlock and its overflow: where the words of the text pattern start, also at a sign that stands alone, and at the end of the text. Ctrl+Shift+Left selects up to these places.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlLeftGetsPastInlineObjectAndParagraphStart)
            TEST_METHOD_PROPERTY(L"Description", L"In caret browsing, Ctrl+Left gets to the start of the text of a RichTextBlock: past an InlineUIContainer, also when a sign that stands alone or a one-letter word follows the object, and past the start of a paragraph.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCtrlRightGetsToEndOfText)
            TEST_METHOD_PROPERTY(L"Description", L"In caret browsing, each Ctrl+Right gets further until the end of the text, and there the caret stays: in a TextBlock and a RichTextBlock, past an InlineUIContainer and into the next paragraph, also when the last word is in a Bold.")
        END_TEST_METHOD()
    };

} } } } } }
