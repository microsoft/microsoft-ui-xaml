// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    // Typography attached properties on the RichTextBlock (LineServices) and TextBlock (DirectWrite layout) text paths.
    class TypographyCoverageIntegrationTests : public WEX::TestClass<TypographyCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TypographyCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRichTextBlockRunsApplyEveryTypographyFeatureValue)
            TEST_METHOD_PROPERTY(L"Description", L"Every non-default value of every Typography property, set on a Span, is inherited by its Run (not by a sibling Run) and the RichTextBlock lays out every line; adjacent Runs with equal typography are shaped together.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextBlockFastPathAppliesEveryTypographyFeatureValue)
            TEST_METHOD_PROPERTY(L"Description", L"Every non-default value of every Typography property round-trips on a plain-text TextBlock, whose DirectWrite layout width matches a RichTextBlock with the same typography.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextBlockFastPathRendersOldStyleNumerals)
            TEST_METHOD_PROPERTY(L"Description", L"NumeralStyle=OldStyle changes the rendered digits of a plain-text TextBlock (DirectWrite layout) in a font whose RichTextBlock rendering shows it implements old-style figures.")
        END_TEST_METHOD()
    };

}}}}}}