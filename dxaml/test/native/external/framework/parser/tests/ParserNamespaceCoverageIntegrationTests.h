// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    class ParserNamespaceCoverageIntegrationTests : public WEX::TestClass<ParserNamespaceCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ParserNamespaceCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(IgnoredUnknownNamespaceAttributeIsSkipped)
            TEST_METHOD_PROPERTY(L"Description", L"An attribute in an mc:Ignorable namespace is skipped while ordinary attributes and child content remain intact on both parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownNamespaceAttributeReportsUnknownProperty)
            TEST_METHOD_PROPERTY(L"Description", L"An attribute in a declared but non-ignorable unknown namespace is rejected with the exact unknown-property error and does not change window content.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnknownAttachedOwnerReportsUnknownAttachableProperty)
            TEST_METHOD_PROPERTY(L"Description", L"A dotted attached-property name with a missing owner type reports the exact unknown-attachable-property diagnostic.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ConditionalXamlDirectiveIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"A normal x:Name directive is accepted, while x:Name from a conditional XAML namespace fails with the documented diagnostic.")
        END_TEST_METHOD()
    };

} } } } } }
