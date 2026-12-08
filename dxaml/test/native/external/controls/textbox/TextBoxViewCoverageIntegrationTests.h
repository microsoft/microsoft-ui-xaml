// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    // The internal TextBoxView content host of TextBox/RichEditBox: its scroll-info implementation (automation scrolling,
    // mouse wheel, bring-into-view), caret, default formatting pushed to the edit engine, and template-dependent layout.
    class TextBoxViewCoverageIntegrationTests : public WEX::TestClass<TextBoxViewCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxViewCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyScrollProviderDrivesTextBoxViewLineAndPageScrolling)
            TEST_METHOD_PROPERTY(L"Description", L"The scroll pattern of a TextBox's inner ScrollViewer scrolls the text by one line (16px) or one viewport per step on both axes, clamps at both ends of the extent, keeps the other axis unchanged, and keeps line steps increasing the offset in a right-to-left TextBox.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMouseWheelAtBoundaryChainsAndCtrlWheelDefersToScrollOwner)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse wheel over a TextBox that is already at its top or bottom edge scrolls the outer ScrollViewer instead, a wheel away from the edges scrolls only the TextBox, Ctrl+wheel never scrolls the TextBox text, and with zooming enabled on its ScrollViewer Ctrl+wheel zooms it in and back out.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBringIntoViewOptionsOnTextBoxView)
            TEST_METHOD_PROPERTY(L"Description", L"StartBringIntoView on the text view of a single-line TextBox scrolls the target into view, applies BringIntoViewOptions.HorizontalOffset in both directions, and keeps the target visible with a horizontal alignment ratio.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHorizontalMouseWheelScrollsNoWrapTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"Tilting the mouse wheel right over a non-wrapping TextBox scrolls its text right by the same amount per notch, and tilting left scrolls it back to the start.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRuntimeInheritedFormattingUpdatesRichEditDefaults)
            TEST_METHOD_PROPERTY(L"Description", L"Runtime changes of the font scale, IsTextScaleFactorEnabled, FontStyle, CharacterSpacing, Language and the ancestor theme of a loaded RichEditBox update the character format of its existing text; with TextReadingOrder UseFlowDirection its default paragraph direction follows FlowDirection, also when TextAlignment is DetectFromContent.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUseFlowDirectionReadingOrderAndJustifyAlignment)
            TEST_METHOD_PROPERTY(L"Description", L"With TextReadingOrder UseFlowDirection a TextBox lays its text out in a paragraph of its FlowDirection and follows FlowDirection changes; TextAlignment Justify stretches a wrapped line to the right edge.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyShiftPageKeysExtendSelectionAcrossAnchor)
            TEST_METHOD_PROPERTY(L"Description", L"Shift+PageDown/PageUp extend the selection from its anchor by a page, shrink it and extend it across the anchor in both directions (also from a one-line selection with a single Shift+PageUp, after which the start stays the active end); an unshifted PageDown collapses it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardContextMenuWithCaretScrolledOutOfView)
            TEST_METHOD_PROPERTY(L"Description", L"Shift+F10 in a TextBox raises ContextMenuOpening once at the caret, inside the TextBox, and still raises it once, without moving the caret or the scroll position, when the caret has been scrolled out of view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCustomTemplateWithoutBorderElementAndContentPresenterPlaceholder)
            TEST_METHOD_PROPERTY(L"Description", L"A TextBox whose custom template has no BorderElement and a ContentPresenter placeholder shows the placeholder text, takes keyboard focus and accepts typed text that starts at the content host's left edge.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRtlKeyboardLayoutCreatesRtlCaret)
            TEST_METHOD_PROPERTY(L"Description", L"Switching a focused TextBox from a known left-to-right keyboard layout (English US) to a right-to-left one (Hebrew) gives its caret the RTL direction indicator (a wider caret with direction-indicator geometry and the same height), and switching back to the left-to-right layout restores the baseline caret size; the indicator is also drawn at a fractional rasterization scale.")
        END_TEST_METHOD()
    };

}}}}}}
