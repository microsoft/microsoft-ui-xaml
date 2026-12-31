// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichTextBlock {

    // RichTextBlock property validation, overflow linking, text pattern children, selection and pointer input on
    // hyperlinks and linked RichTextBlocks, font scale, foreground animation and character rectangles in an overflow chain.
    class RichTextBlockCoverageIntegrationTests : public WEX::TestClass<RichTextBlockCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichTextBlockCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyInvalidPropertyValuesAndDetachedContentAccessors)
            TEST_METHOD_PROPERTY(L"Description", L"A null FontFamily, a negative LineHeight or MaxLines and a non-RichTextBlockOverflow OverflowContentTarget are rejected and leave the previous value; zero is accepted; HighContrastAdjustment round-trips; ContentStart, ContentEnd and the automation name work on RichTextBlocks whose blocks were never created.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyStyleSetterLineHeightAndMaxLinesApply)
            TEST_METHOD_PROPERTY(L"Description", L"LineHeight and MaxLines supplied by Style setters are validated and applied (two 30 px lines are shown), and local values then override them.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyVisualStateKeyFramesSetLineHeightAndMaxLines)
            TEST_METHOD_PROPERTY(L"Description", L"A visual state whose key frames give LineHeight and MaxLines as text limits a TextBlock and a RichTextBlock to two 40 px lines and its RichTextBlockOverflow to one, until the state ends.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLineHeightAndMaxLinesKeyFramesAreValidated)
            TEST_METHOD_PROPERTY(L"Description", L"Key frames of LineHeight and MaxLines of TextBlock, RichTextBlock and RichTextBlockOverflow take a number of another type, and fail for 'abc' and '-1' with the error that Width gives, without a change of the value. Null is refused too.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyParagraphMarginAppliesStringResourceAndRejectsBrushThemeResource)
            TEST_METHOD_PROPERTY(L"Description", L"Markup that sets the Margin of a Paragraph from a String resource applies the margin on all sides, and a Brush ThemeResource fails to load with an error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyParagraphMarginAndTextIndentChangesRemeasure)
            TEST_METHOD_PROPERTY(L"Description", L"Changing a laid-out paragraph's Margin grows the RichTextBlock by the vertical margin and moves its text by the margin; changing TextIndent moves only the first line's text horizontally.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowTargetRelinkingAndStealing)
            TEST_METHOD_PROPERTY(L"Description", L"A second RichTextBlock that targets an already linked RichTextBlockOverflow takes it over from the first one, which keeps its selection; retargeting and clearing the target release the previous overflow.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFontScaleChangeRemeasuresRichTextBlock)
            TEST_METHOD_PROPERTY(L"Description", L"A text scale factor change re-measures a loaded RichTextBlock with the scaled font size, leaves a RichTextBlock with IsTextScaleFactorEnabled=false unchanged, and restoring the scale restores the size.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionChangeRaisesUiaTextSelectionChanged)
            TEST_METHOD_PROPERTY(L"Description", L"While a UI Automation client listens for TextSelectionChanged, selection changes of a RichTextBlock are reported from that RichTextBlock, and a RichTextBlock whose selection changes before it has an automation peer reports its next change.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // Uses the in-proc UIA client.
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextPatternRangeFromChildFindsNestedHyperlinks)
            TEST_METHOD_PROPERTY(L"Description", L"The RichTextBlock text pattern returns the range of each Hyperlink child, also for Hyperlinks nested in Span and Bold/Italic, and no range for a Hyperlink of another RichTextBlock.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHyperlinkPointerStateTransitions)
            TEST_METHOD_PROPERTY(L"Description", L"Mouse hover, press, capture loss and release over Hyperlinks in a RichTextBlock switch the Hyperlink foreground between its normal, pointer-over and pressed brushes, and only a press and release on the same Hyperlink raises Click.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMouseTapAndDoubleClickOnLinkedRichTextBlock)
            TEST_METHOD_PROPERTY(L"Description", L"In a RichTextBlock linked to a RichTextBlockOverflow, a mouse click on text collapses the selection and a double-click selects the clicked word.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyForegroundColorAnimationOnRichTextBlock)
            TEST_METHOD_PROPERTY(L"Description", L"A ColorAnimation of a selectable RichTextBlock's foreground brush renders the unselected text in an intermediate color while paused half way, and in the target color after it completes; while a longer animation runs, the on-screen text color moves from red towards blue between two screen samples.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCharacterRectsAcrossOverflowChain)
            TEST_METHOD_PROPERTY(L"Description", L"TextPointer.GetCharacterRect reports positions of a RichTextBlock linked to a chain of two RichTextBlockOverflows relative to the element that displays them.")
        END_TEST_METHOD()

    };

} } } } } }
