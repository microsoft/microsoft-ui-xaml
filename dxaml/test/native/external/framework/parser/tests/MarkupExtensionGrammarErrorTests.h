// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    class MarkupExtensionGrammarErrorTests : public WEX::TestClass<MarkupExtensionGrammarErrorTests>
    {
    public:
        BEGIN_TEST_CLASS(MarkupExtensionGrammarErrorTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyMalformedMarkupExtensionArgumentsAreRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that markup extensions with malformed argument grammar "
                L"(missing closing brace, missing type, named argument without a value, positional argument after a named one, "
                L"a second positional argument, a separator where an argument is expected, a trailing comma, a positional "
                L"argument on x:Null) fail to load with E_XAMLPARSEFAILED at the attribute's line and position, that a missing "
                L"closing brace is diagnosed with the expected '}', that breaking different grammar rules (missing closing brace, "
                L"missing type, missing value, extra positional argument, trailing comma) produces different diagnoses, and that "
                L"well-formed named and positional arguments load.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNestedMarkupExtensionAsPositionalBindingPath)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on the text parser route that a markup extension nested as the positional argument of a Binding ('{Binding {x:Null}}') is accepted as the Binding's Path: the binding has no path and, like '{Binding}', shows the DataContext itself and follows DataContext changes.")
        END_TEST_METHOD()
    };

} } } } } }
