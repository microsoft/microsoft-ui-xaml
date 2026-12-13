// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    class XamlTextContentRulesTests : public WEX::TestClass<XamlTextContentRulesTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlTextContentRulesTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyXmlNamespaceSpecialNames)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that xml:lang sets FrameworkElement.Language, that "
                L"a conditionally declared xml namespace cannot be used for the lang directive (E_XAMLPARSEFAILED at the attribute), "
                L"and that the xml namespace defines no other attributes, no types (an xml:-prefixed object element or attached property "
                L"owner fails with E_XAMLPARSEFAILED at its position, naming the type) and no markup extension types (such markup fails to load).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyXmlSpacePreserveKeepsWhitespaceOnlyContent)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that xml:space='preserve' keeps whitespace-only "
                L"content that is the whole value of a property element, a string content property, an inline collection "
                L"content property or a text-convertible object element, that whitespace which cannot be content is still "
                L"ignored, and that the same whitespace is discarded without xml:space.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWhitespaceAndTextInCollectionContent)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that a property element in a namespace whose "
                L"condition is false is ignored together with its whitespace and children, that whitespace between inlines of "
                L"an explicit InlineCollection element is kept, and that loose text is not a valid item of a GradientStopCollection "
                L"or ResourceDictionary even after an ignored conditional attribute (E_XAMLPARSEFAILED), while real items load.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidElementContentIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that an object element inside a type without a "
                L"content property and a property element directly inside another property element fail to load with "
                L"E_XAMLPARSEFAILED at the offending element's line and position (the content diagnosis names the parent type and the "
                L"rejected content type), while valid element content loads.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDuplicateNameReportsFrameworkElementName)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that setting Name both as an attribute and as a "
                L"property element fails to load with E_XAMLPARSEFAILED at the property element's line and position and that the error "
                L"names the public property Microsoft.UI.Xaml.FrameworkElement.Name, while a single Name loads.")
        END_TEST_METHOD()
    };

} } } } } }
