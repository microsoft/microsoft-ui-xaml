// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace Image {

        class ImageCastingSourceInteropTests : public WEX::TestClass<ImageCastingSourceInteropTests>
        {
        public:
            BEGIN_TEST_CLASS(ImageCastingSourceInteropTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(CastingSourcePreferredUriAndCastingProperties)
                TEST_METHOD_PROPERTY(L"Description", L"An Image casting source keeps its PreferredSourceUri and reports picture casting, unprotected content and the preferred URI scheme to a casting consumer through ICastingSourceInfo.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(CastingControllerAdvisesAndUnadvisesEventHandlers)
                TEST_METHOD_PROPERTY(L"Description", L"The casting controller hands out distinct non-zero cookies for advised casting event handlers, unadvises them, rejects unknown cookies and a null handler, and notifies no handler without a casting connection.")
            END_TEST_METHOD()
        };

    } } }
} } } }
