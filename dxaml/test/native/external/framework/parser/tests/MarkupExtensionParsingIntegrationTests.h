// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    // Covers how attribute markup extensions ("{TypeName arguments}") are scanned: resolution of the
    // extension type name, resolution of named-argument property names (plain, owner-qualified and
    // directive-prefixed), and lexing of argument values (escapes, quotes, the "{}" escape and text
    // after the closing brace).
    class MarkupExtensionParsingIntegrationTests : public WEX::TestClass<MarkupExtensionParsingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(MarkupExtensionParsingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyMarkupExtensionTypeNameErrors)
            TEST_METHOD_PROPERTY(L"Description", L"A markup extension whose type name is malformed, uses an undeclared prefix, cannot be resolved, or names a type that is not a markup extension raises a XAML parse error naming the offending name; valid extensions (Binding, x:Null) load.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMarkupExtensionDottedPropertyNames)
            TEST_METHOD_PROPERTY(L"Description", L"Named markup extension arguments may be qualified with the extension's own type name (Binding.Path=...) and are applied exactly like the unqualified form.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMarkupExtensionUnknownPropertyErrors)
            TEST_METHOD_PROPERTY(L"Description", L"A named markup extension argument that does not resolve to a property (unknown owner type, unknown attachable property, unknown property, unknown x: directive) raises a XAML parse error naming the property and the type it was looked up on.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMarkupExtensionValueLexing)
            TEST_METHOD_PROPERTY(L"Description", L"Markup extension argument values honor backslash escapes, quoted literals (keeping commas, braces and spaces), the {} escape and whitespace trimming; misplaced or unclosed quotes and text or whitespace after the closing brace raise a XAML parse error.")
        END_TEST_METHOD()
    };

} } } } } }
