// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ResourceLoading {

    class MrtPackagedResourceIntegrationTests : public WEX::TestClass<MrtPackagedResourceIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(MrtPackagedResourceIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(FontFamilyFromPackagedNonFontFileFallsBack)
            TEST_METHOD_PROPERTY(L"Description", L"A FontFamily whose ms-appx source is a packaged file that is not a font falls back like a FontFamily whose source file does not exist: the text renders with a non-empty size equal to the missing-file case and no exception is raised.")
        END_TEST_METHOD()
    };

} } } } } }
