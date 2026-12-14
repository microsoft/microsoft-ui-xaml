// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SymbolIcon {

    class IconElementCoverageIntegrationTests : public WEX::TestClass<IconElementCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(IconElementCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySymbolIconGlyphForEverySymbol)
            TEST_METHOD_PROPERTY(L"Description", L"Sets SymbolIcon.Symbol to every Symbol value and an undefined value; each renders one Private Use Area glyph, distinct per symbol except Favorite and OutlineStar, which share the Segoe Fluent Icons FavoriteStar glyph U+E734, and matching the published code points.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIconSourceElementSwapsAndEmptyMeasure)
            TEST_METHOD_PROPERTY(L"Description", L"An IconSourceElement without IconSource measures to zero with no children; swapping icon sources replaces the hosted icon and a null source removes it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIconElementsLegacyGridTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"With the icon no-Grid optimization disabled, FontIcon and BitmapIcon host their TextBlock/Image inside a Grid that tracks Glyph and image changes.")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{IconNoGridOptimization:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBitmapIconFailedSourceAndRecovery)
            TEST_METHOD_PROPERTY(L"Description", L"A BitmapIcon whose UriSource fails to load stays blank without error and shows the image after a valid UriSource is set.")
        END_TEST_METHOD()
    };

} } } } } }
