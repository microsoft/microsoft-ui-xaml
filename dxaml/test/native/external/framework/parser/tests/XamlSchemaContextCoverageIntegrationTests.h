// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    // Covers x:Uid resource entries whose names are fully qualified ("[using:Namespace]Type.Property"),
    // which XamlSchemaContext resolves to (attached) properties.
    class XamlSchemaContextCoverageIntegrationTests : public WEX::TestClass<XamlSchemaContextCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlSchemaContextCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyUidFullyQualifiedAttachedPropertiesApply)
            TEST_METHOD_PROPERTY(L"Description", L"x:Uid entries named [using:Namespace]Type.Property (also the Type/Property form) set attached properties on every element using the Uid, on the text and XBF parser routes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUidMalformedFullyQualifiedPropertyNamesFail)
            TEST_METHOD_PROPERTY(L"Description", L"x:Uid entries with malformed or unresolvable fully qualified names, and using: namespaces containing spaces, make the load fail on both parser routes.")
        END_TEST_METHOD()
    };

} } } } } }
