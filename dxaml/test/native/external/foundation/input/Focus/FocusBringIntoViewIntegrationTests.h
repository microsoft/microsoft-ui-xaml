// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

//
// Keyboard focus asks for the focused element to be brought into view (focus manager -> input pane processor ->
// bring-into-view handler). These tests check the rectangle requested through UIElement.BringIntoViewRequested:
// for a text control larger than its ScrollViewer it is aligned with the caret, and a root Canvas registered as a
// scroll port acts as the scroller of its children and of open popups; a ScrollViewer in an open bottom app bar is the
// scroller of its own content.
//
class FocusBringIntoViewIntegrationTests : public WEX::TestClass<FocusBringIntoViewIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(FocusBringIntoViewIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(KeyboardFocusOnOversizeTextBoxAlignsCaretBackEdge)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that keyboard focus on a TextBox larger than its ScrollViewer viewport requests the viewport-sized rectangle at the TextBox's right and bottom edges when the caret is past three quarters of the viewport, and the top-left one when the caret is at the start, and that the ScrollViewer scrolls accordingly.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(KeyboardFocusCaretAlignmentThreshold)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that with the caret past three quarters of the viewport width, a TextBox narrower than 1.75 viewport widths is aligned on its right edge, while a wider one is aligned on the caret with 20 pixels of padding on each side.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(KeyboardFocusInScrollPortCanvasRootRaisesBringIntoView)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that with a root Canvas, keyboard focus requests no bring-into-view until the Canvas is registered as a scroll port; afterwards it requests the element bounds padded by 20 pixels within the window height for a Canvas child and for a Button in an open parentless Popup, a taller-than-window child is clipped to the window height, and programmatic focus requests nothing.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(KeyboardFocusInBottomAppBarScrollViewerRaisesBringIntoView)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that with a root Canvas (no root ScrollViewer) and an open Page.BottomAppBar hosted in an open popup, keyboard focus on a Button inside a ScrollViewer in the app bar raises exactly one BringIntoViewRequested on that Button and leaves the app bar open, while programmatic focus moving to the same Button raises none.")
    END_TEST_METHOD()
};

}
