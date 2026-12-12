// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Image {

        class ImageCastingConnectionIntegrationTests : public WEX::TestClass<ImageCastingConnectionIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ImageCastingConnectionIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(ConnectAndDisconnectSucceedRepeatedlyWithoutNotifyingHandlers)
                TEST_METHOD_PROPERTY(L"Description", L"Connecting and disconnecting the casting controller of an Image succeeds, also repeatedly and back to back and after another Image with its own connected casting controller was released, leaves the Image unchanged, and notifies no casting handler because no remote renderer is attached.")
            END_TEST_METHOD()
        };

    } } }
} } } }
