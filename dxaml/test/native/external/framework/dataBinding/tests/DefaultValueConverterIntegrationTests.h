// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

        class DefaultValueConverterIntegrationTests : public WEX::TestClass<DefaultValueConverterIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(DefaultValueConverterIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(ConvertValueConvertsBetweenNumericTypes)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlBindingHelper.ConvertValue converts boxed Char16, Int16, UInt16, UInt32, Int64, UInt64 and Single values to Double, and Double values to each numeric type with truncation toward zero.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ConvertValueFormatsNumbersAsStringsAndParsesChar16)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlBindingHelper.ConvertValue formats boundary numeric values and Char16 as strings, and parses a one-character string as Char16.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TwoWayBindingKeepsSourceWhenConvertBackIsUnsupported)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that explicit UpdateSource on TwoWay bindings whose built-in conversion has no reverse direction (String/Uri, Uri/String, Uri/ImageSource, String/enum, Boolean/String) keeps the source value and the new target value.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(NavigationStateRejectsUnsupportedParameterType)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that Frame.GetNavigationState fails with E_FAIL while the navigation history holds a parameter that is not a basic type, and serializes again once that entry is gone.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } }
} } } }
