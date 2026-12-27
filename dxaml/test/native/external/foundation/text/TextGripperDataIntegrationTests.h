// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

        // The test hook that reports the positions of the touch selection grippers of a text element.
        class TextGripperDataIntegrationTests : public WEX::TestClass<TextGripperDataIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(TextGripperDataIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(VerifyGripperDataHookRequiresShownGrippers)
                TEST_METHOD_PROPERTY(L"Description", L"GetGripperData fails without writing any data for TextBlock, RichTextBlock and RichTextBlockOverflow elements whose selection shows no grippers (or that have no selection or no source), and reports E_NOTIMPL for an element that is not a text element.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } }
} } } }
