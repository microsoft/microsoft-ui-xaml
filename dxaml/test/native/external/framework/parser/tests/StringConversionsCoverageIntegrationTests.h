// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    // Text-to-value conversions of numbers, time spans, matrices, flags enums and property paths, through
    // markup attributes, XamlBindingHelper.ConvertValue and Storyboard.TargetProperty.
    class StringConversionsCoverageIntegrationTests : public WEX::TestClass<StringConversionsCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(StringConversionsCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyNumericAttributeEdgeCases)
            TEST_METHOD_PROPERTY(L"Description", L"Double attributes accept signed exponents, exponents beyond two digits and Infinity with trailing spaces; malformed or out-of-range Double values and empty, sign-only or overflowing Int32 values fail to load, on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTimeSpanAndRepeatBehaviorAttributeEdgeCases)
            TEST_METHOD_PROPERTY(L"Description", L"A negative day.hours:minutes:seconds.fraction BeginTime parses to the exact tick count and a fractional RepeatBehavior count is kept; TimeSpan strings with missing minutes, out-of-range parts or too many digits and a negative repeat count fail to load, on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMatrixAndMatrix3DAttributeFormats)
            TEST_METHOD_PROPERTY(L"Description", L"Matrix and Matrix3D attributes accept comma-plus-space and space separated values and a leading-space Identity; non-numeric entries and too few values fail to load, on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyConvertValueFlagsEnumColorAndPointEdgeCases)
            TEST_METHOD_PROPERTY(L"Description", L"XamlBindingHelper.ConvertValue combines space-padded flags enum members and parses short hex colors and decimal enum values; a leading or doubled comma in a flags enum, a bare '#' color, a Point with a third value, non-numeric text or a trailing NUL character and out-of-range decimal enum values fail with E_INVALIDARG.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyStoryboardTargetPropertyWithEmptyNameSegmentFailsToBegin)
            TEST_METHOD_PROPERTY(L"Description", L"Storyboard.Begin fails with E_NER_INVALID_OPERATION for a TargetProperty whose type or property name segment is empty and leaves the target unchanged, while the well-formed '(UIElement.Opacity)' path animates the same target.")
        END_TEST_METHOD()
    };

} } } } } }
