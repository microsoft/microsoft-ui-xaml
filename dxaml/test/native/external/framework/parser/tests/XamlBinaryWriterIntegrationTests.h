// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    // Covers XamlBinaryWriter.Write: argument validation, input streams that have no readable content or whose
    // read fails (app-implemented doubles), and the binary form of XAML, or the place of its error.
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

        BEGIN_TEST_METHOD(VerifyWriteGivesBinaryXaml)
            TEST_METHOD_PROPERTY(L"Description", L"Write gives the binary form of the smallest page and of a page with resources, a style, a template and visual states, and reports no error.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWriteReportsWhereXamlIsWrong)
            TEST_METHOD_PROPERTY(L"Description", L"For an unknown type, property or markup extension, a property that is set twice, a missing end tag, a text that is no XAML and an empty one, Write returns the index of the stream, the line and the position, writes the stream before it and leaves the output of the wrong one empty.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAppTypesStayUsableAfterWrite)
            TEST_METHOD_PROPERTY(L"Description", L"After Write was the first one to look for an app's own type, XamlReader.Load can still create it.")
        END_TEST_METHOD()
    };

} } } } } }
