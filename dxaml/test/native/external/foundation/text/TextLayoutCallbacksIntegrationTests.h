// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

        // RichTextBlock line layout: tab stops, character spacing, trimming, side bearings, overflow line breaks, content-detected alignment and digit substitution.
        class TextLayoutCallbacksIntegrationTests : public WEX::TestClass<TextLayoutCallbacksIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(TextLayoutCallbacksIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(VerifyTabCharacterAdvancesToDefaultIncrementalTabStop)
                TEST_METHOD_PROPERTY(L"Description", L"A tab advances to the next multiple of four times the paragraph font size, also when the text before it ends just before a stop, and a larger run font size does not change the stops.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyCharacterSpacingClampAndZeroWidthSpace)
                TEST_METHOD_PROPERTY(L"Description", L"A zero width space takes no horizontal space, also in a font whose U+200B glyph has an advance, and a large negative CharacterSpacing never moves a character before the previous one.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyTrimmingWithoutLayoutRoundingAndRightToLeftClip)
                TEST_METHOD_PROPERTY(L"Description", L"With UseLayoutRounding off, a NoWrap RichTextBlock reports IsTextTrimmed when it is one pixel narrower than its text and not when it is one pixel wider, for left-to-right and right-to-left text; with layout rounding a sub-pixel overhang is not trimmed; TextTrimming=Clip cuts left-to-right and right-to-left text at the edge of the content area.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyTrimSideBearingsInRightToLeftParagraph)
                TEST_METHOD_PROPERTY(L"Description", L"OpticalMarginAlignment=TrimSideBearings moves a right-to-left line toward its start edge by the right side bearing of its edge glyph (from the font design metrics) and leaves a line whose edge glyph has no positive side bearing in place.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyDetectFromContentAlignsToDetectedReadingDirection)
                TEST_METHOD_PROPERTY(L"Description", L"With TextReadingOrder=UseFlowDirection, TextAlignment=DetectFromContent aligns a paragraph to the left edge when its content is left-to-right and to the right edge when it is right-to-left, for both FlowDirection values.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyDigitsFollowNativeDigitSubstitutionOfRunLanguage)
                TEST_METHOD_PROPERTY(L"Description", L"Digits in a run whose Language uses native digit substitution (bn-BD) are laid out as that language's native digits; the percent sign is kept.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyPositiveCharacterSpacingAfterReverseDirectionRun)
                TEST_METHOD_PROPERTY(L"Description", L"Positive CharacterSpacing widens a left-to-right run that follows a right-to-left run by the same amount per character as an all left-to-right line, and the last letter of the right-to-left run keeps its spacing when the left-to-right run follows it directly.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyNarrowerWidthKeepsParagraphBreakPosition)
                TEST_METHOD_PROPERTY(L"Description", L"Narrowing a RichTextBlock whose lines still fit keeps the text that flows into its overflow unchanged; a lower height at the same width, or narrowing below a line width, moves it.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } }
} } } }
