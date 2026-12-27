// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

    class BindingConversionFailureIntegrationTests : public WEX::TestClass<BindingConversionFailureIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(BindingConversionFailureIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ConverterReturningUnsetValueUsesFallbackAndSkipsSourceUpdate)
            TEST_METHOD_PROPERTY(L"Description", L"When IValueConverter.Convert returns DependencyProperty.UnsetValue the target gets the Binding's FallbackValue (or the property default without one); when ConvertBack returns UnsetValue, UpdateSource calls the converter but leaves the source unchanged. A pass-through converter is the control that does update the source.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnconvertibleFallbackValueUsesPropertyDefault)
            TEST_METHOD_PROPERTY(L"Description", L"A FallbackValue that cannot be converted to the target property type is ignored and each target property gets its own default (Width NaN, MinWidth 0, MaxWidth +Infinity), while a convertible FallbackValue is applied (Height 12). Runs on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FailingSourceSetterIsSwallowedAndReportedThroughBindingFailed)
            TEST_METHOD_PROPERTY(L"Description", L"When the source property setter of a TwoWay binding throws, UpdateSource does not throw, the target keeps the new value and the source keeps the old one; with binding tracing not forced no BindingFailed event is raised (checked when no debugger is attached), with tracing forced exactly one BindingFailed reports the failed write-back for Path='Value'.")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{BindingValidation:true;BindingValidation:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BuiltInValueForCustomTypedPropertyFallsBack)
            TEST_METHOD_PROPERTY(L"Description", L"Binding a built-in value (a string, a TextBlock) to a dependency property of a custom type it is not an instance of leaves the property at its default (null) and reports a conversion failure through BindingFailed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TwoWayUpdateIntoCustomTypedSourceRejectsBuiltInValue)
            TEST_METHOD_PROPERTY(L"Description", L"UpdateSource of a TwoWay binding whose source property has a custom type does not throw and does not store a built-in string in it (the source keeps null) and reports a conversion failure for Path='Vector' through BindingFailed; writing an unvalidated custom-typed value back does not throw either (a no-throw check; the stored source value is not asserted).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BindingFailedTraceReportsTargetNameAndNullValues)
            TEST_METHOD_PROPERTY(L"Description", L"With binding tracing forced, a conversion failure on a named target reports the target's x:Name, a converter that returns null for a Double target property reports a value of type 'null'; each target falls back to its property default. Runs on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ThemeChangeLosingFallbackThemeResourceKeepsValue)
            TEST_METHOD_PROPERTY(L"Description", L"On both parser routes, a binding that shows its FallbackValue, given as a {ThemeResource}, keeps showing the last resolved value without throwing when the element's theme changes to a theme dictionary that no longer contains the key, while a sibling binding whose key exists in the new theme follows the change.")
        END_TEST_METHOD()
    };

} } } } } }
