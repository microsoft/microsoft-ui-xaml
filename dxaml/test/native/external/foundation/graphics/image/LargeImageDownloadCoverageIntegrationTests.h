// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class LargeImageDownloadCoverageIntegrationTests : public WEX::TestClass<LargeImageDownloadCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(LargeImageDownloadCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyLargeFileUriBitmapImageDecodesExactly)
        TEST_METHOD_PROPERTY(L"Description", L"Loads generated BMP files of 10,239,999, 10,240,000 and more than 20,971,520 bytes through file URIs and verifies each opens with its exact pixel size and striped colors.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyLoopbackHttpImageDownloadPieces)
        TEST_METHOD_PROPERTY(L"Description", L"Downloads BMP files from an in-test loopback HTTP server in delayed pieces (HTTP/1.1 without and with Content-Length, large HTTP/1.0, and a more than 20,971,520-byte HTTP/1.1 body whose first piece is 100000 bytes) and verifies each opens with its exact pixel size and striped colors.")
    END_TEST_METHOD()
};

} } } } } }
