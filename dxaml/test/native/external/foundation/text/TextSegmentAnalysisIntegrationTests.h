// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class TextSegmentAnalysisIntegrationTests : public WEX::TestClass<TextSegmentAnalysisIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextSegmentAnalysisIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRunFlowDirectionInsertsEmbeddingAndMark)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Run with an explicit FlowDirection in a right-to-left RichTextBlock changes bidi resolution on screen: a LeftToRight Run keeps its trailing neutral inside a left-to-right embedding, and a RightToLeft Run is bounded by right-to-left marks so a neutral before the next Latin Run resolves right-to-left; Runs without FlowDirection resolve the same neutrals differently, and Latin letters stay left to right.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCaretStopsStayOutsideIndivisibleClusters)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that caret positions inside an indivisible cluster (Devanagari consonant + vowel sign, and a Latin letter + combining acute accent in one Run) are drawn at a cluster edge and that hit testing at 40% and 60% of the cluster returns its leading and trailing boundaries, while two Latin letters ('ab' in Nirmala UI, and 'fi' in Palatino Linotype when its default ligatures join them into one glyph, which is checked against the same text with ligatures off) still split at their boundary.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCombiningMarkAfterSubstitutedDigitStaysInItsCluster)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a combining acute accent after a digit stays in the digit's cluster both with native digit substitution (Language bn-BD) and without it (en-US): the position between digit and mark is drawn at a cluster edge, hit testing across the cluster returns only its leading or trailing boundary, and the substituted cluster is laid out with a different width than the Western one. Skipped where bn-BD does not use native digit substitution.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
