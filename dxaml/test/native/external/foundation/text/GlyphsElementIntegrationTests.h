// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class GlyphsElementIntegrationTests : public WEX::TestClass<GlyphsElementIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(GlyphsElementIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyIndicesMarkupDeterminesNaturalSize)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a live Glyphs reports ActualWidth as the sum of its glyph advances (font design advances, or Indices advances in percent of the em size, with UnicodeString supplying omitted or trailing glyphs) and ActualHeight as the font ascent plus descent, for every Indices syntax form and two em sizes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidIndicesFailNaturalSizeAndTreeEntry)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ActualWidth and ActualHeight of a live Glyphs with invalid Indices or a negative em size throw the parser's exact HRESULT (E_INVALIDARG for a non-numeric integer, E_UNEXPECTED otherwise), except that a number beyond 32 bits and a cluster codepoint count above 65535 only have to fail and leave the Glyphs measuring a following valid value exactly, that a valid Indices value restores the exact width after a rendered frame, and that a Glyphs with invalid Indices is rejected by Children.Append with E_UNEXPECTED without being added.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNaturalSizeIsZeroUntilGlyphsCanRender)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ActualWidth and ActualHeight are 0 without throwing while a Glyphs cannot render (detached with an absolute FontUri, no FontUri, no Indices or UnicodeString, default em size 0), and become the exact glyph size once the same element enters the live tree or gets an em size, next to a positive control.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGlyphsHitTestUsesGlyphRunBounds)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that FindElementsInHostCoordinates (point and rect) finds a Glyphs inside its glyph run bounds and not outside them, for the default origin, explicit OriginY 30 and 0, OriginX, a vertical and a negative horizontal glyph offset, and finds a Glyphs without a font inside its Width x Height box only.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGlyphsRenderOnlyWithFillAndNonZeroEmSize)
            TEST_METHOD_PROPERTY(L"Description", L"Validates with RenderTargetBitmap that a Glyphs without Fill or with em size 0 draws nothing while a filled sibling draws its glyph, that both draw the same glyph once they get a Fill and an em size, and that a rendered Glyphs redraws the glyph box of a new glyph, of a new OriginX and of a valid glyph after a frame with invalid Indices.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGlyphsFillColorAnimationRendersFinalColor)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a ColorAnimation of a Glyphs' SolidColorBrush Fill completes, leaves the brush Blue (HoldEnd) and that RenderTargetBitmap then shows blue and no red glyph pixels, after a red-only initial capture.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGlyphsRerenderAfterDeviceLost)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a rendered Glyphs draws the same glyph box after a simulated device loss and still redraws a different glyph afterwards.")
        END_TEST_METHOD()
    };

} } } } } }
