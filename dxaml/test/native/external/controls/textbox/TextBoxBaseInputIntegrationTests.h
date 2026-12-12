// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class TextBoxBaseInputIntegrationTests : public WEX::TestClass<TextBoxBaseInputIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxBaseInputIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyMiddleClickFocusesWithoutEditingText)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a middle mouse click on an unfocused TextBox gives it pointer focus without changing its text or caret position, raising TextChanged or creating a selection, and that the TextBox stays usable: left clicking after the text end (one extra click tolerated) places the caret at the end and a typed character is appended with exactly one TextChanged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShiftClickExtendsSelectionFromCaret)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a Shift+click past the end of the text extends the selection from the caret to the text end without changing the text.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEnterIsBlockedInWrappingSingleLineTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that Enter inserts no line break in a wrapping TextBox with AcceptsReturn=False and bubbles to the parent unhandled, while with AcceptsReturn=True it inserts a carriage return and is handled.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClearingAndRestoringContextFlyoutSwitchesMenuMode)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies with ContextMenuOpening left unhandled that Shift+F10 opens the default ContextFlyout (positive control), that after clearing ContextFlyout Shift+F10 and a right click inside the text each still raise ContextMenuOpening inside the TextBox (from the re-enabled RichEdit menu) but open no XAML popup, and that after assigning a new MenuFlyout Shift+F10 raises ContextMenuOpening again and opens the MenuFlyout, which Escape closes.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShiftF10ContextFlyoutInRightToLeftTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that the Shift+F10 context menu anchor reported by ContextMenuOpening follows the selection end in a left-to-right TextBox and the selection start in a right-to-left TextBox: it ignores moves of the other selection edge, moves with its own edge and keeps its vertical position.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClearedSelectionHighlightColorIsRecreatedOnRender)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that after SelectionHighlightColor is cleared, focusing the TextBox and selecting text recreates the brush exactly once without the app reading the property, and that the recreated color equals the default color of a cleared TextBox.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRetemplatingMovesTextViewBetweenContentHosts)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that re-templating a TextBox moves its text view from the old ScrollViewer host into a Grid host as its only child, and that restoring the default template removes the view from the Grid, attaches it to a new ScrollViewer and typing works again.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyXButtonClickDoesNotMoveCaretOrEditText)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that pressing and releasing the first extended mouse button (XButton1) over a focused TextBox raises PointerPressed with IsXButton1Pressed and PointerReleased, while the TextBox keeps focus, text and caret position.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyProgrammaticSelectAfterTextAppendScrollsCaretIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that when a focused multi-line TextBox gets many more lines and its caret is moved to the end in the same UI tick, the TextBox scrolls so that the caret at the end of the text is inside its viewport.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
