// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    // Keyboard routing into the text selection of selectable TextBlock and RichTextBlock elements: keys handled by
    // hosted controls, repeated select-all and selection calls, caret browsing keys and the context flyout close path.
    class TextSelectionKeyboardRoutingIntegrationTests : public WEX::TestClass<TextSelectionKeyboardRoutingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextSelectionKeyboardRoutingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyHandledKeysFromEmbeddedControlsDoNotReachSelection)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+A in a TextBox hosted in a selectable RichTextBlock selects the TextBox text and Space on a hosted Button raises Click once while the RichTextBlock keeps its selection 'beta'; Shift+F10 and the context menu key handled by the hosted Button raise no RichTextBlock ContextMenuOpening, while on the RichTextBlock itself each raises it exactly once and keeps the selection; Ctrl+A on the RichTextBlock selects all of its run text; with an empty selection the context menu keys raise no ContextMenuOpening.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRepeatedSelectAllAndSameRangeSelectRaiseNoSelectionChanged)
            TEST_METHOD_PROPERTY(L"Description", L"TextBlock and RichTextBlock each raise SelectionChanged exactly once per real change: a repeated SelectAll, a Select of the selected range and a repeated Ctrl+A raise none; SelectAll, Ctrl+A and a Select that changes only the end or only the start raise one and select exactly that range; changes of one element are not counted by the other's handler.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCaretBrowsingCollapsesSelectionsAndFollowsOverflowRemoval)
            TEST_METHOD_PROPERTY(L"Description", L"With caret browsing on (caret seen in RenderTargetBitmap captures): keyboard focus puts the caret at the first character of a TextBlock; no caret shows left of a non-empty selection; Right/Left collapse a selection to its end/start and Right shows the caret at the new position and not at the old one; End/Home go to the end/start of the current line. Ctrl+End moves caret and focus from a RichTextBlock into its overflow; after the overflow is removed the selection is kept and no caret shows in the RichTextBlock, and the overflow comes back without a caret; then Ctrl+Home/Ctrl+End move the caret to the RichTextBlock (focused) and back into the overflow (focused), with no caret left in the other element.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyContextFlyoutClosedAfterFocusMovedKeepsSelectionAndHidesHighlight)
            TEST_METHOD_PROPERTY(L"Description", L"A TextBlock whose context flyout took focus keeps its selection highlighted; after focus moves to a Button and the flyout closes, the Button keeps focus, the selection text is kept and no highlight pixels remain. When Esc closes the flyout instead, focus returns to the TextBlock and the highlight has the same pixel count as before.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCaretBrowsingCaretStopsBlinkingAfterTimeout)
            TEST_METHOD_PROPERTY(L"Description", L"With caret browsing on, the caret of a focused TextBlock blinks (captures with and without caret pixels) right after it is placed; after the 5 s energy-saving timeout it stays shown in every capture of two blink cycles at the same position; Right moves the caret by one character and the caret blinks again.")
        END_TEST_METHOD()
    };

} } } } } }
