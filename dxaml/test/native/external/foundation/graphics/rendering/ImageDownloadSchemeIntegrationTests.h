// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics {

        class ImageDownloadSchemeIntegrationTests : public WEX::TestClass<ImageDownloadSchemeIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ImageDownloadSchemeIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)

            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(BitmapImageWithUnreachableHttpUriRaisesImageFailed)
                TEST_METHOD_PROPERTY(L"Description", L"An Image in the live tree whose BitmapImage.UriSource is an http URI to a refused local port goes through the downloader and raises ImageFailed exactly once (on the BitmapImage and the Image), never ImageOpened, and keeps a 0x0 pixel size and its UriSource.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } }
} } } }
