// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Text {

        // Font selection for RichTextBlock text: fonts loaded from an app font file and variable font axes.
        class FontCollectionIntegrationTests : public WEX::TestClass<FontCollectionIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(FontCollectionIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(VerifyAppDataFontFileIsUsedByFontFamilyUri)
                TEST_METHOD_PROPERTY(L"Description", L"A FontFamily that names a font file in the app's local data folder lays text out with that font's advances, and a missing file falls back to the default font.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyAppDataFontFileResolvesTypographicFamilyName)
                TEST_METHOD_PROPERTY(L"Description", L"A FontFamily that names an app data font file by its typographic family name (Segoe UI Black is in the typographic family Segoe UI) lays text out with that file's face, not with the default font.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(VerifyFontStretchSelectsVariableFontWidth)
                TEST_METHOD_PROPERTY(L"Description", L"Every FontStretch value selects the matching width of a variable font, clamped to the width range of the font; Condensed and Normal select the same widths when the font is loaded from an app data file.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } }
} } } }
