// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    // Covers XamlBinaryWriter.Write argument validation and its handling of input streams that have no
    // readable content or whose read fails. The streams are app-implemented doubles; no XAML text is ever
    // handed to the binary generator.
    class XamlBinaryWriterIntegrationTests : public WEX::TestClass<XamlBinaryWriterIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlBinaryWriterIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyWriteValidatesArgumentsAndStreamCounts)
            TEST_METHOD_PROPERTY(L"Description", L"Write rejects null input/output vectors and a null metadata provider with E_INVALIDARG, succeeds with an all-zero error information for zero streams, and fails without reading any stream when the input and output counts differ or an input entry is null.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWriteSkipsStreamsWithoutInputAndPropagatesReadFailures)
            TEST_METHOD_PROPERTY(L"Description", L"Write skips input streams that provide no input stream (success, all-zero error information, output untouched) and fails with the stream's own error when reading an input stream fails, without touching the paired output stream.")
        END_TEST_METHOD()
    };

} } } } } }
