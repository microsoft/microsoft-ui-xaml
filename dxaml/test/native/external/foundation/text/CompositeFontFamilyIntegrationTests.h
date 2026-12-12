// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class CompositeFontFamilyIntegrationTests : public WEX::TestClass<CompositeFontFamilyIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CompositeFontFamilyIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyFontFamilyNameEscapesAreDecoded)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that RichTextBlock FontFamily names decode %nn escapes (digits including 0 and 9, lower-case hex a, e and f, upper-case hex F) and keep a doubled comma as a literal comma: escaped names lay out like the unescaped family, a single comma separates families, and a name containing a doubled or escaped comma resolves to no installed family.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNumberSubstitutedSeparatorsLayOutLikeNativeDigits)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a number with group and decimal separators in a RichTextBlock Run whose Language uses native digit substitution (bn-BD) is laid out exactly like the same number written with literal Bengali digits at every caret position, including after each separator, and differently from Western digits; and, where the machine has the ks-Arab-IN separators and U+060C font coverage, that in a 'Consolas, Segoe UI' RichTextBlock a ks-Arab-IN Run (decimal '.', group U+060C) lays out '.' with the Consolas advance and ',' with an advance that is not Consolas' (fallback to a font that has U+060C).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidFontFamilyEscapeFailsMeasure)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that measuring a RichTextBlock (outside the tree) whose FontFamily contains a %nn escape with a character that is not a hex digit (just outside 0-9, a-f and A-F, or a letter beyond f/F) fails with WC_E_HEXDIGIT, while names whose escapes use the boundary digits 0, 9, a, f and F measure successfully to the width of the unescaped family.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
