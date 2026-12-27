// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class CharacterSpacingShapingTests : public WEX::TestClass<CharacterSpacingShapingTests>
    {
    public:
        BEGIN_TEST_CLASS(CharacterSpacingShapingTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyNegativeCharacterSpacingCollapsesAdvancesAtZero)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that negative CharacterSpacing narrows every character except the paragraph's last one by the spacing, including the last character of a run followed by another run, and that a spacing larger than a glyph advance collapses those advances to exactly zero (the text is as wide as its last character).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCharacterSpacingSkipsCombiningMarksAndOghamSpaceMark)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that positive CharacterSpacing adds exactly one spacing per base character except the paragraph's last one, none for a combining mark and none for U+1680 Ogham space marks before the run's last character (also inside one Segoe UI Historic run, where they follow a spaced letter), only the word spaces and the run's last letter of an Arabic run get spacing, and that a combining dot below stays under its base character (inside a run and at the end of a run followed by another run).")
        END_TEST_METHOD()
    };

} } } } } }
