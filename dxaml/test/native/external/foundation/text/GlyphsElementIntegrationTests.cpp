// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GlyphsElementIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <ControlHelper.h>
#include "FileLoader.h"
#include "TextIntegrationTestHelpers.h"
#include <dwrite.h>

#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' ";
        const wchar_t c_arialRelativeUri[] = L"./resources/native/external/foundation/graphics/rendering/arial.ttf";
        const wchar_t c_arialAppxUri[] = L"ms-appx:///resources/native/external/foundation/graphics/rendering/arial.ttf";
        const double c_sizeTolerance = 1e-3;

        // Glyph indices of the deployed test Arial font; the tests check them against the font's cmap first.
        const UINT16 c_glyphNotDef = 0;
        const UINT16 c_glyphA = 36;
        const UINT16 c_glyphB = 37;
        const UINT16 c_glyphW = 58;
        const UINT16 c_glyphF = 73;
        const UINT16 c_glyphI = 76;

        // Design metrics of the deployed test Arial font, read with DWrite from the same file the Glyphs elements load,
        // so the expected sizes come from the font itself and not from XAML.
        class ArialMetrics
        {
        public:
            ArialMetrics()
            {
                const std::wstring path = std::wstring(GetPackageFolder()->Data()) + L"resources\\native\\external\\foundation\\graphics\\rendering\\arial.ttf";
                wrl::ComPtr<IDWriteFactory> factory;
                VERIFY_SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory.GetAddressOf())));
                wrl::ComPtr<IDWriteFontFile> file;
                VERIFY_SUCCEEDED(factory->CreateFontFileReference(path.c_str(), nullptr, &file));
                VERIFY_SUCCEEDED(factory->CreateFontFace(DWRITE_FONT_FACE_TYPE_TRUETYPE, 1, file.GetAddressOf(), 0, DWRITE_FONT_SIMULATIONS_NONE, &m_face));
                m_face->GetMetrics(&m_metrics);
                VERIFY_IS_GREATER_THAN(m_metrics.designUnitsPerEm, static_cast<UINT16>(0));
            }

            UINT16 GlyphFor(wchar_t ch) const
            {
                const UINT32 codePoint = ch;
                UINT16 glyph = 0;
                VERIFY_SUCCEEDED(m_face->GetGlyphIndices(&codePoint, 1, &glyph));
                return glyph;
            }

            DWRITE_GLYPH_METRICS Metrics(UINT16 glyph) const
            {
                DWRITE_GLYPH_METRICS metrics = {};
                VERIFY_SUCCEEDED(m_face->GetDesignGlyphMetrics(&glyph, 1, &metrics, FALSE));
                return metrics;
            }

            double Advance(UINT16 glyph, double em) const
            {
                return Metrics(glyph).advanceWidth * em / m_metrics.designUnitsPerEm;
            }

            double LeftSideBearing(UINT16 glyph, double em) const
            {
                return Metrics(glyph).leftSideBearing * em / m_metrics.designUnitsPerEm;
            }

            double InkWidth(UINT16 glyph, double em) const
            {
                const DWRITE_GLYPH_METRICS metrics = Metrics(glyph);
                return (static_cast<double>(metrics.advanceWidth) - metrics.leftSideBearing - metrics.rightSideBearing) * em / m_metrics.designUnitsPerEm;
            }

            double Ascent(double em) const
            {
                return m_metrics.ascent * em / m_metrics.designUnitsPerEm;
            }

            double Height(double em) const
            {
                return (static_cast<double>(m_metrics.ascent) + m_metrics.descent) * em / m_metrics.designUnitsPerEm;
            }

        private:
            wrl::ComPtr<IDWriteFontFace> m_face;
            DWRITE_FONT_METRICS m_metrics = {};
        };

        void VerifyArialGlyphIndices(const ArialMetrics& arial)
        {
            VERIFY_ARE_EQUAL(c_glyphA, arial.GlyphFor(L'A'), L"Precondition: 'A' is glyph 36 in the test Arial font");
            VERIFY_ARE_EQUAL(c_glyphB, arial.GlyphFor(L'B'), L"Precondition: 'B' is glyph 37");
            VERIFY_ARE_EQUAL(c_glyphW, arial.GlyphFor(L'W'), L"Precondition: 'W' is glyph 58");
            VERIFY_ARE_EQUAL(c_glyphF, arial.GlyphFor(L'f'), L"Precondition: 'f' is glyph 73");
            VERIFY_ARE_EQUAL(c_glyphI, arial.GlyphFor(L'i'), L"Precondition: 'i' is glyph 76");
        }

        template <typename T>
        T^ LoadMarkup(const std::wstring& markup)
        {
            return safe_cast<T^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
        }

        // A Glyphs whose FontUri is relative; it resolves against the app base URI once the element is live.
        std::wstring GlyphsMarkup(const std::wstring& attributes, bool withFont = true, bool withFill = true)
        {
            std::wstring markup = L"<Glyphs";
            markup += c_xmlns;
            if (withFont)
            {
                markup += L"FontUri='";
                markup += c_arialRelativeUri;
                markup += L"' ";
            }
            if (withFill)
            {
                markup += L"Fill='Black' ";
            }
            markup += attributes;
            markup += L"/>";
            return markup;
        }

        // ActualWidth/ActualHeight with the HRESULT of a throwing getter. The HRESULTs default to S_OK so that an exact
        // failure check cannot pass when nothing is thrown. Call on the UI thread.
        struct NaturalSize
        {
            HRESULT widthResult = S_OK;
            double width = -1.0;
            HRESULT heightResult = S_OK;
            double height = -1.0;
        };

        NaturalSize ReadNaturalSize(xaml::FrameworkElement^ element)
        {
            NaturalSize size;
            try
            {
                size.width = element->ActualWidth;
            }
            catch (Platform::Exception^ e)
            {
                size.widthResult = e->HResult;
            }
            try
            {
                size.height = element->ActualHeight;
            }
            catch (Platform::Exception^ e)
            {
                size.heightResult = e->HResult;
            }
            return size;
        }

        void VerifyNaturalSize(const NaturalSize& size, double expectedWidth, double expectedHeight, const std::wstring& what)
        {
            LOG_OUTPUT(L"%s: width %.6f (0x%08X) height %.6f (0x%08X), expected %.6f x %.6f", what.c_str(), size.width,
                static_cast<unsigned int>(size.widthResult), size.height, static_cast<unsigned int>(size.heightResult), expectedWidth, expectedHeight);
            VERIFY_ARE_EQUAL(S_OK, size.widthResult, (what + L": ActualWidth does not throw").c_str());
            VERIFY_ARE_EQUAL(S_OK, size.heightResult, (what + L": ActualHeight does not throw").c_str());
            VERIFY_IS_LESS_THAN(std::abs(size.width - expectedWidth), c_sizeTolerance, (what + L": ActualWidth").c_str());
            VERIFY_IS_LESS_THAN(std::abs(size.height - expectedHeight), c_sizeTolerance, (what + L": ActualHeight").c_str());
        }

        void VerifyNaturalSizeFails(const NaturalSize& size, HRESULT expected, const std::wstring& what)
        {
            LOG_OUTPUT(L"%s: ActualWidth 0x%08X ActualHeight 0x%08X, expected 0x%08X", what.c_str(),
                static_cast<unsigned int>(size.widthResult), static_cast<unsigned int>(size.heightResult), static_cast<unsigned int>(expected));
            VERIFY_ARE_EQUAL(expected, size.widthResult, (what + L": ActualWidth HRESULT").c_str());
            VERIFY_ARE_EQUAL(expected, size.heightResult, (what + L": ActualHeight HRESULT").c_str());
        }

        void SetGlyphsContent(xaml_docs::Glyphs^ glyphs, const wchar_t* indices, const wchar_t* unicodeString)
        {
            if (indices != nullptr)
            {
                glyphs->Indices = ref new Platform::String(indices);
            }
            else
            {
                glyphs->ClearValue(xaml_docs::Glyphs::IndicesProperty);
            }
            if (unicodeString != nullptr)
            {
                glyphs->UnicodeString = ref new Platform::String(unicodeString);
            }
            else
            {
                glyphs->ClearValue(xaml_docs::Glyphs::UnicodeStringProperty);
            }
        }

        std::wstring Describe(const wchar_t* indices, const wchar_t* unicodeString)
        {
            std::wstring text = L"Indices '";
            text += indices != nullptr ? indices : L"(unset)";
            text += L"' UnicodeString '";
            text += unicodeString != nullptr ? unicodeString : L"(unset)";
            text += L"'";
            return text;
        }

        bool ContainsElement(wfc::IIterable<xaml::UIElement^>^ elements, xaml::UIElement^ target)
        {
            for (auto element : elements)
            {
                if (ControlHelper::AreSameObject(reinterpret_cast<IUnknown*>(element), reinterpret_cast<IUnknown*>(target)))
                {
                    return true;
                }
            }
            return false;
        }

        xaml_media::SolidColorBrush^ MakeBrush(unsigned char r, unsigned char g, unsigned char b)
        {
            return ref new xaml_media::SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(255, r, g, b));
        }

        // BGRA8 pixels of 'element' rendered with RenderTargetBitmap (TextIntegrationTestHelpers::CaptureElement fails the
        // test on a failed or partial capture, so every pixel check below reads a complete capture).
        struct Pixels
        {
            int width = 0;
            int height = 0;
            std::vector<unsigned char> bgra;

            template <typename Predicate>
            int Count(int left, int top, int right, int bottom, Predicate predicate) const
            {
                int count = 0;
                for (int y = (std::max)(0, top); y < (std::min)(height, bottom); y++)
                {
                    for (int x = (std::max)(0, left); x < (std::min)(width, right); x++)
                    {
                        const size_t offset = (static_cast<size_t>(y) * width + x) * 4;
                        if (offset + 3 < bgra.size() && predicate(bgra[offset], bgra[offset + 1], bgra[offset + 2], bgra[offset + 3]))
                        {
                            count++;
                        }
                    }
                }
                return count;
            }
        };

        Pixels Capture(xaml::UIElement^ element)
        {
            TextIntegrationTestHelpers::Capture capture = TextIntegrationTestHelpers::CaptureElement(element);
            Pixels result;
            result.width = capture.width;
            result.height = capture.height;
            result.bgra = std::move(capture.pixels);
            return result;
        }

        bool IsInk(unsigned char b, unsigned char g, unsigned char r, unsigned char a)
        {
            return a > 128 && b < 100 && g < 100 && r < 100;
        }

        // Bounding box (inclusive) and count of dark pixels inside [left, right) x [top, bottom).
        struct InkBox
        {
            int left = INT_MAX;
            int top = INT_MAX;
            int right = -1;
            int bottom = -1;
            int count = 0;

            int Width() const { return count > 0 ? right - left + 1 : 0; }
        };

        InkBox FindInk(const Pixels& pixels, int left, int top, int right, int bottom)
        {
            InkBox box;
            for (int y = (std::max)(0, top); y < (std::min)(pixels.height, bottom); y++)
            {
                for (int x = (std::max)(0, left); x < (std::min)(pixels.width, right); x++)
                {
                    const size_t offset = (static_cast<size_t>(y) * pixels.width + x) * 4;
                    if (offset + 3 < pixels.bgra.size() && IsInk(pixels.bgra[offset], pixels.bgra[offset + 1], pixels.bgra[offset + 2], pixels.bgra[offset + 3]))
                    {
                        box.left = (std::min)(box.left, x);
                        box.right = (std::max)(box.right, x);
                        box.top = (std::min)(box.top, y);
                        box.bottom = (std::max)(box.bottom, y);
                        box.count++;
                    }
                }
            }
            return box;
        }

        void LogInk(const wchar_t* what, const InkBox& box)
        {
            LOG_OUTPUT(L"%s: %d ink pixels, box x %d..%d y %d..%d", what, box.count, box.left, box.right, box.top, box.bottom);
        }

        // 'actual' is 'expected' moved right by 'dx' (within one pixel per edge).
        void VerifyInkBoxShifted(const InkBox& expected, const InkBox& actual, int dx, const wchar_t* what)
        {
            VERIFY_IS_GREATER_THAN(actual.count, 0, what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(actual.left - (expected.left + dx)), 1, what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(actual.right - (expected.right + dx)), 1, what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(actual.top - expected.top), 1, what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(actual.bottom - expected.bottom), 1, what);
        }

        // The ink of 'glyph' at em size 'em' drawn at x = 'originX' (layout x plus OriginX): its width and left edge come
        // from the glyph's design ink extent (antialiasing tolerance 3 px; glyphs 36 and 58 differ by about 10 px).
        void VerifyGlyphInk(const ArialMetrics& arial, const InkBox& box, UINT16 glyph, double em, double originX, const wchar_t* what)
        {
            const double inkWidth = arial.InkWidth(glyph, em);
            const double inkLeft = originX + arial.LeftSideBearing(glyph, em);
            LOG_OUTPUT(L"%s: expected ink width %.2f from x %.2f", what, inkWidth, inkLeft);
            VERIFY_IS_GREATER_THAN(box.count, 0, what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(box.Width() - inkWidth), 3.0, what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(box.left - inkLeft), 3.0, what);
        }
    }

    bool GlyphsElementIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool GlyphsElementIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool GlyphsElementIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void GlyphsElementIntegrationTests::VerifyIndicesMarkupDeterminesNaturalSize()
    {
        // Catches: markup advances ignored or not scaled by em/100, offsets added to the advance, cluster specs
        // miscounted, UnicodeString glyphs beyond Indices dropped, index 65535 not mapped through the cmap, or the
        // height not taken from the font ascent plus descent.
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        const ArialMetrics arial;
        VerifyArialGlyphIndices(arial);
        const double em = 20;
        const double a = arial.Advance(c_glyphA, em);
        const double b = arial.Advance(c_glyphB, em);
        const double height = arial.Height(em);

        struct Case
        {
            const wchar_t* indices;         // nullptr: Indices unset
            const wchar_t* unicodeString;   // nullptr: UnicodeString unset
            double width;
        };
        const Case cases[] =
        {
            { L"36", nullptr, a },
            { L"36;37", nullptr, a + b },
            // Advances in Indices are percent of the em size and replace the design advance.
            { L"36,50", nullptr, 10.0 },
            { L"36,50;37,25", nullptr, 15.0 },
            // Horizontal and vertical glyph offsets do not change the advance.
            { L"36,,10", nullptr, a },
            { L"36,,,50", nullptr, a },
            { L" 36 , 50 ; 37 ", nullptr, 10.0 + b },
            { L"36;", nullptr, a },
            // Cluster specifications: two codepoints in one glyph, one codepoint in two glyphs, and a two-glyph ligature.
            { L"(2)36", nullptr, a },
            { L"(1:2)36;37", nullptr, a + b },
            { L"(2:2)73;76", L"fi", arial.Advance(c_glyphF, em) + arial.Advance(c_glyphI, em) },
            // UnicodeString supplies the glyphs of characters beyond the Indices codepoints and omitted glyph indices.
            { L"36", L"AB", a + b },
            { L"36", L"A", a },
            { L",50", L"W", 10.0 },
            { L"65535", L"W", arial.Advance(c_glyphW, em) },
            { L"0", nullptr, arial.Advance(c_glyphNotDef, em) },
            { nullptr, L"AB", a + b },
        };

        xaml_controls::Canvas^ canvas = nullptr;
        xaml_docs::Glyphs^ glyphs = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { canvas = nullptr; glyphs = nullptr; });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            canvas = ref new xaml_controls::Canvas();
            glyphs = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='20' Indices='36'"));
            canvas->Children->Append(glyphs);
            TestServices::WindowHelper->WindowContent = canvas;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<NaturalSize> sizes;
        NaturalSize largeAdvance;
        NaturalSize largeDesign;
        RunOnUIThread([&]()
        {
            for (const auto& c : cases)
            {
                SetGlyphsContent(glyphs, c.indices, c.unicodeString);
                sizes.push_back(ReadNaturalSize(glyphs));
            }

            // Both the markup advance and the font metrics scale with the em size.
            SetGlyphsContent(glyphs, L"36,50", nullptr);
            glyphs->FontRenderingEmSize = 40;
            largeAdvance = ReadNaturalSize(glyphs);
            SetGlyphsContent(glyphs, L"36", nullptr);
            largeDesign = ReadNaturalSize(glyphs);
        });

        for (size_t i = 0; i < _countof(cases); i++)
        {
            VerifyNaturalSize(sizes[i], cases[i].width, height, Describe(cases[i].indices, cases[i].unicodeString));
        }
        VerifyNaturalSize(largeAdvance, 20.0, arial.Height(40), L"em 40, Indices '36,50'");
        VerifyNaturalSize(largeDesign, arial.Advance(c_glyphA, 40), arial.Height(40), L"em 40, Indices '36'");
    }

    void GlyphsElementIntegrationTests::VerifyInvalidIndicesFailNaturalSizeAndTreeEntry()
    {
        // Catches: a parse or validation error that is swallowed (size reported instead of a failure), a wrong
        // HRESULT for a syntax error, range checks off by one (65535/65536, 0/-1, cluster count 0), an invalid state
        // that survives a valid value, and a live-tree entry that does not validate the glyph data.
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        const ArialMetrics arial;
        VerifyArialGlyphIndices(arial);

        struct Case
        {
            const wchar_t* indices;
            HRESULT expected;
        };
        // Expected value for cases that only have to be rejected; any failure HRESULT is accepted for them.
        const HRESULT c_anyFailure = S_OK;
        // UnicodeString is unset in every case, so glyph indices cannot come from it. The glyph index range (0..65535)
        // is the 16-bit glyph id of the Indices format and is checked with its exact HRESULT. The 32-bit overflow of a
        // number and an upper bound on the cluster codepoint count are limits of the parser, not of the documented
        // format (which only requires a positive count), so those cases only check that the value is rejected and that
        // a valid value afterwards is measured normally.
        const Case cases[] =
        {
            { L"x", E_INVALIDARG },               // no digits where a glyph index is expected
            { L"(", E_INVALIDARG },               // no digits where a cluster size is expected
            { L"99999999999", c_anyFailure },     // does not fit 32 bits
            { L"-1", E_UNEXPECTED },              // glyph index below 0
            { L"65536", E_UNEXPECTED },           // glyph index above 65535
            { L"(0)36", E_UNEXPECTED },           // cluster codepoint count below 1
            { L"(1:0)36", E_UNEXPECTED },         // cluster glyph count below 1
            { L"(65536)36", c_anyFailure },       // cluster codepoint count beyond the parser's 16-bit count
            { L"(1:2)36;(1)37", E_UNEXPECTED },   // new cluster inside a two-glyph cluster
            { L"(2 36", E_UNEXPECTED },           // missing ')'
            { L"36x", E_UNEXPECTED },             // glyph index followed by neither ',' nor ';'
            { L"36,50,1,2,3", E_UNEXPECTED },     // more than index, advance, u and v offsets
            { L"36,x", E_UNEXPECTED },            // non-numeric advance
            { L"(1:2)36", E_UNEXPECTED },         // string ends inside a two-glyph cluster
            { L",50", E_UNEXPECTED },             // omitted glyph index without a UnicodeString character
            { L"65535", E_UNEXPECTED },           // 65535 means 'omitted', same as above
            { L"(2)", E_UNEXPECTED },             // a multi-codepoint cluster needs explicit glyph indices
            { L"(1:2)36;,50", E_UNEXPECTED },     // a multi-glyph cluster needs explicit glyph indices
            { L"36;;37", E_UNEXPECTED },          // empty glyph specification between separators
            { L";", E_UNEXPECTED },
        };

        xaml_controls::Canvas^ canvas = nullptr;
        xaml_docs::Glyphs^ glyphs = nullptr;
        xaml_docs::Glyphs^ rejected = nullptr;
        xaml_docs::Glyphs^ accepted = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { canvas = nullptr; glyphs = nullptr; rejected = nullptr; accepted = nullptr; });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            canvas = ref new xaml_controls::Canvas();
            glyphs = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='20' Indices='36'"));
            canvas->Children->Append(glyphs);
            TestServices::WindowHelper->WindowContent = canvas;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<NaturalSize> sizes;
        std::vector<NaturalSize> afterRejection;
        NaturalSize negativeEm;
        NaturalSize restoredEm;
        RunOnUIThread([&]()
        {
            for (const auto& c : cases)
            {
                SetGlyphsContent(glyphs, c.indices, nullptr);
                sizes.push_back(ReadNaturalSize(glyphs));
                if (c.expected == c_anyFailure)
                {
                    SetGlyphsContent(glyphs, L"36", nullptr);
                    afterRejection.push_back(ReadNaturalSize(glyphs));
                }
            }

            SetGlyphsContent(glyphs, L"36", nullptr);
            glyphs->FontRenderingEmSize = -1;
            negativeEm = ReadNaturalSize(glyphs);
            glyphs->FontRenderingEmSize = 20;
            restoredEm = ReadNaturalSize(glyphs);
        });

        size_t afterRejectionIndex = 0;
        for (size_t i = 0; i < _countof(cases); i++)
        {
            const std::wstring what = Describe(cases[i].indices, nullptr);
            if (cases[i].expected == c_anyFailure)
            {
                LOG_OUTPUT(L"%s: ActualWidth 0x%08X ActualHeight 0x%08X, expected any failure", what.c_str(),
                    static_cast<unsigned int>(sizes[i].widthResult), static_cast<unsigned int>(sizes[i].heightResult));
                VERIFY_IS_TRUE(FAILED(sizes[i].widthResult), (what + L": ActualWidth fails").c_str());
                VERIFY_IS_TRUE(FAILED(sizes[i].heightResult), (what + L": ActualHeight fails").c_str());
                VerifyNaturalSize(afterRejection[afterRejectionIndex++], arial.Advance(c_glyphA, 20), arial.Height(20),
                    what + L" then Indices '36'");
            }
            else
            {
                VerifyNaturalSizeFails(sizes[i], cases[i].expected, what);
            }
        }
        VerifyNaturalSizeFails(negativeEm, E_UNEXPECTED, L"FontRenderingEmSize -1");
        VerifyNaturalSize(restoredEm, arial.Advance(c_glyphA, 20), arial.Height(20), L"FontRenderingEmSize 20 again");

        // Invalid Indices stay invalid across a layout and render pass, and a valid value afterwards fully recovers.
        RunOnUIThread([&]() { glyphs->Indices = L"36x"; });
        TestServices::WindowHelper->WaitForIdle();
        NaturalSize invalidAfterFrame;
        NaturalSize recovered;
        RunOnUIThread([&]()
        {
            invalidAfterFrame = ReadNaturalSize(glyphs);
            glyphs->Indices = L"36;37";
            recovered = ReadNaturalSize(glyphs);
        });
        VerifyNaturalSizeFails(invalidAfterFrame, E_UNEXPECTED, L"Indices '36x' after a frame");
        VerifyNaturalSize(recovered, arial.Advance(c_glyphA, 20) + arial.Advance(c_glyphB, 20), arial.Height(20), L"Indices '36;37' after the invalid frame");

        // Entering the live tree validates the glyph data: the invalid element is rejected and not added, a valid one is added.
        HRESULT rejectedResult = S_OK;
        unsigned int sizeAfterRejected = 0;
        HRESULT acceptedResult = S_OK;
        unsigned int sizeAfterAccepted = 0;
        NaturalSize acceptedSize;
        RunOnUIThread([&]()
        {
            rejected = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='20' Indices='36x'"));
            try
            {
                canvas->Children->Append(rejected);
            }
            catch (Platform::Exception^ e)
            {
                rejectedResult = e->HResult;
            }
            sizeAfterRejected = canvas->Children->Size;

            accepted = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='20' Indices='37'"));
            try
            {
                canvas->Children->Append(accepted);
            }
            catch (Platform::Exception^ e)
            {
                acceptedResult = e->HResult;
            }
            sizeAfterAccepted = canvas->Children->Size;
            acceptedSize = ReadNaturalSize(accepted);
        });
        VERIFY_ARE_EQUAL(E_UNEXPECTED, rejectedResult, L"Children.Append of a Glyphs with Indices '36x' fails");
        VERIFY_ARE_EQUAL(1u, sizeAfterRejected, L"The rejected Glyphs was not added");
        VERIFY_ARE_EQUAL(S_OK, acceptedResult, L"Children.Append of a Glyphs with Indices '37' succeeds");
        VERIFY_ARE_EQUAL(2u, sizeAfterAccepted, L"The valid Glyphs was added");
        VerifyNaturalSize(acceptedSize, arial.Advance(c_glyphB, 20), arial.Height(20), L"Appended Glyphs with Indices '37'");
    }

    void GlyphsElementIntegrationTests::VerifyNaturalSizeIsZeroUntilGlyphsCanRender()
    {
        // Catches: a pending font (no base URI outside the tree, no FontUri) reported as a failure instead of 0, a
        // Glyphs without text or with em size 0 reporting a size, and the size not updating once the font resolves.
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        const ArialMetrics arial;
        VerifyArialGlyphIndices(arial);
        const double a = arial.Advance(c_glyphA, 20);
        const double height = arial.Height(20);

        xaml_controls::Canvas^ canvas = nullptr;
        xaml_docs::Glyphs^ detached = nullptr;
        xaml_docs::Glyphs^ noFont = nullptr;
        xaml_docs::Glyphs^ noText = nullptr;
        xaml_docs::Glyphs^ defaultEm = nullptr;
        xaml_docs::Glyphs^ control = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { canvas = nullptr; detached = nullptr; noFont = nullptr; noText = nullptr; defaultEm = nullptr; control = nullptr; });
            }
            catch (...)
            {
            }
        });

        NaturalSize detachedSize;
        RunOnUIThread([&]()
        {
            // An absolute FontUri, but the element has neither a base URI nor a place in the live tree yet.
            detached = ref new xaml_docs::Glyphs();
            detached->FontUri = ref new wf::Uri(ref new Platform::String(c_arialAppxUri));
            detached->FontRenderingEmSize = 20;
            detached->UnicodeString = L"A";
            detached->Fill = MakeBrush(0, 0, 0);
            detachedSize = ReadNaturalSize(detached);

            canvas = ref new xaml_controls::Canvas();
            noFont = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='20' UnicodeString='A'", false /*withFont*/));
            noText = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='20'"));
            defaultEm = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"UnicodeString='A'"));
            control = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='20' UnicodeString='A'"));
            // Known product issue: CGlyphs::DetermineGlyphsAndPositions asserts (chk builds terminate) that the shared
            // glyph path builder has more codepoint capacity than the Glyphs needs, which fails for a Glyphs with neither
            // Indices nor UnicodeString when no Glyphs with text has entered the tree before it. The positive control is
            // therefore added first; once fixed, the order no longer matters.
            canvas->Children->Append(control);
            canvas->Children->Append(noFont);
            canvas->Children->Append(noText);
            canvas->Children->Append(defaultEm);
            TestServices::WindowHelper->WindowContent = canvas;
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyNaturalSize(detachedSize, 0.0, 0.0, L"Detached Glyphs with an ms-appx FontUri");

        NaturalSize noFontSize, noTextSize, defaultEmSize, controlSize, attachedSize, emSetSize;
        RunOnUIThread([&]()
        {
            noFontSize = ReadNaturalSize(noFont);
            noTextSize = ReadNaturalSize(noText);
            defaultEmSize = ReadNaturalSize(defaultEm);
            controlSize = ReadNaturalSize(control);

            canvas->Children->Append(detached);
            attachedSize = ReadNaturalSize(detached);
            defaultEm->FontRenderingEmSize = 20;
            emSetSize = ReadNaturalSize(defaultEm);
        });
        VerifyNaturalSize(noFontSize, 0.0, 0.0, L"Live Glyphs without FontUri");
        VerifyNaturalSize(noTextSize, 0.0, 0.0, L"Live Glyphs without Indices and UnicodeString");
        VerifyNaturalSize(defaultEmSize, 0.0, 0.0, L"Live Glyphs with the default FontRenderingEmSize");
        VerifyNaturalSize(controlSize, a, height, L"Positive control");
        VerifyNaturalSize(attachedSize, a, height, L"The detached Glyphs after it entered the live tree");
        VerifyNaturalSize(emSetSize, a, height, L"The default-em Glyphs after FontRenderingEmSize 20");
    }

    void GlyphsElementIntegrationTests::VerifyGlyphsHitTestUsesGlyphRunBounds()
    {
        // Catches: hit testing against the layout slot (a Glyphs in a Canvas has a 0x0 slot) instead of the glyph run,
        // an unset OriginY treated like OriginY 0 (or the reverse), OriginX or glyph offsets ignored, the first-glyph
        // vertical offset applied with the wrong sign, and width/height swapped for a Glyphs without a font.
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        const ArialMetrics arial;
        VerifyArialGlyphIndices(arial);
        // At em 20 glyph 36 advances 13.3 px, the ascent is 18.1 px and ascent plus descent is 22.3 px. With the
        // default origin the glyph box is (0, 0)-(13.3, 22.3); OriginY 30 moves it to y 11.9..34.2, OriginY 0 to
        // y -18.1..4.2; a vertical offset of 50 percent (10 px) moves it up to y -10..12.3; a second glyph with a
        // -50 percent offset and no advance before it starts at x -10. Every probe point is at least 3 px from an edge.
        LOG_OUTPUT(L"Arial em 20: advance %.3f ascent %.3f height %.3f", arial.Advance(c_glyphA, 20), arial.Ascent(20), arial.Height(20));

        struct Probe
        {
            float x;
            float y;
            bool hit;
        };
        struct Case
        {
            const wchar_t* name;
            const wchar_t* attributes;
            bool withFont;
            std::vector<Probe> probes;
        };
        const std::vector<Case> cases =
        {
            { L"default origin", L"FontRenderingEmSize='20' Indices='36'", true, { { 6, 11, true }, { 6, 25, false }, { 6, -5, false }, { 16, 11, false }, { -3, 11, false } } },
            { L"OriginY 30", L"FontRenderingEmSize='20' Indices='36' OriginY='30'", true, { { 6, 30, true }, { 6, 5, false } } },
            { L"OriginY 0", L"FontRenderingEmSize='20' Indices='36' OriginY='0'", true, { { 6, -10, true }, { 6, 11, false } } },
            { L"OriginX 50", L"FontRenderingEmSize='20' Indices='36' OriginX='50'", true, { { 56, 11, true }, { 6, 11, false } } },
            { L"vertical offset", L"FontRenderingEmSize='20' Indices='36,,,50'", true, { { 6, -5, true }, { 6, 17, false } } },
            { L"negative horizontal offset", L"FontRenderingEmSize='20' Indices='36,0;37,,-50'", true, { { -5, 11, true }, { -15, 11, false } } },
            { L"no font, 100x50", L"FontRenderingEmSize='20' UnicodeString='A' Width='100' Height='50'", false, { { 90, 40, true }, { 110, 25, false }, { 40, 90, false } } },
        };

        for (const auto& c : cases)
        {
            xaml_controls::Canvas^ canvas = nullptr;
            xaml_docs::Glyphs^ glyphs = nullptr;
            auto releaseOnUIThread = wil::scope_exit([&]()
            {
                try
                {
                    RunOnUIThread([&]() { canvas = nullptr; glyphs = nullptr; });
                }
                catch (...)
                {
                }
            });

            RunOnUIThread([&]()
            {
                canvas = ref new xaml_controls::Canvas();
                canvas->Width = 400;
                canvas->Height = 300;
                glyphs = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(c.attributes, c.withFont));
                xaml_controls::Canvas::SetLeft(glyphs, 100);
                xaml_controls::Canvas::SetTop(glyphs, 100);
                canvas->Children->Append(glyphs);
                TestServices::WindowHelper->WindowContent = canvas;
            });
            TestServices::WindowHelper->WaitForIdle();

            struct Result
            {
                bool byPoint;
                bool byRect;
            };
            std::vector<Result> results;
            RunOnUIThread([&]()
            {
                const wf::Point origin = glyphs->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0));
                for (const auto& probe : c.probes)
                {
                    const wf::Point point(origin.X + probe.x, origin.Y + probe.y);
                    Result result;
                    result.byPoint = ContainsElement(xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(point, canvas), glyphs);
                    result.byRect = ContainsElement(xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(wf::Rect(point.X - 0.5f, point.Y - 0.5f, 1, 1), canvas), glyphs);
                    results.push_back(result);
                }
            });

            for (size_t i = 0; i < c.probes.size(); i++)
            {
                LOG_OUTPUT(L"%s at local (%.0f, %.0f): point %d rect %d, expected %d", c.name, c.probes[i].x, c.probes[i].y,
                    results[i].byPoint ? 1 : 0, results[i].byRect ? 1 : 0, c.probes[i].hit ? 1 : 0);
                VERIFY_ARE_EQUAL(c.probes[i].hit, results[i].byPoint, c.name);
                VERIFY_ARE_EQUAL(c.probes[i].hit, results[i].byRect, c.name);
            }
        }
    }

    void GlyphsElementIntegrationTests::VerifyGlyphsRenderOnlyWithFillAndNonZeroEmSize()
    {
        // Catches: a Glyphs without Fill or with em size 0 drawing anyway, no redraw after Indices or OriginX changes,
        // and a Glyphs that stops drawing for good after a frame with invalid Indices.
        // Not checked here: clearing Fill, setting em size 0 or invalid Indices on an already rendered Glyphs (the
        // drawing context keeps its previous glyph run because CGlyphs::DrawGlyphRun returns before Clear() when
        // PreRender reports nothing to draw, so the old glyph is still drawn), and capturing while Indices are invalid
        // (RenderTargetBitmap of such a tree terminates the process).
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        const ArialMetrics arial;
        VerifyArialGlyphIndices(arial);

        xaml_controls::Border^ border = nullptr;
        xaml_docs::Glyphs^ target = nullptr;
        xaml_docs::Glyphs^ noFill = nullptr;
        xaml_docs::Glyphs^ zeroEm = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { border = nullptr; target = nullptr; noFill = nullptr; zeroEm = nullptr; });
            }
            catch (...)
            {
            }
        });

        // Three 100 px columns on white: the filled em 40 glyph at x 20, the same glyph without Fill at x 120 and
        // with the default em size 0 at x 220.
        RunOnUIThread([&]()
        {
            border = ref new xaml_controls::Border();
            border->Width = 300;
            border->Height = 100;
            border->Background = MakeBrush(255, 255, 255);
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->VerticalAlignment = xaml::VerticalAlignment::Top;
            auto canvas = ref new xaml_controls::Canvas();
            border->Child = canvas;
            target = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='40' Indices='36'"));
            noFill = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='40' Indices='36'", true /*withFont*/, false /*withFill*/));
            zeroEm = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"Indices='36'"));
            xaml_controls::Canvas::SetLeft(target, 20);
            xaml_controls::Canvas::SetLeft(noFill, 120);
            xaml_controls::Canvas::SetLeft(zeroEm, 220);
            for (auto glyphs : { target, noFill, zeroEm })
            {
                xaml_controls::Canvas::SetTop(glyphs, 20);
                canvas->Children->Append(glyphs);
            }
            TestServices::WindowHelper->WindowContent = border;
        });
        TestServices::WindowHelper->WaitForIdle();

        const Pixels initial = Capture(border);
        const InkBox targetInk = FindInk(initial, 0, 0, 100, 100);
        LogInk(L"Filled glyph", targetInk);
        LogInk(L"Glyph without Fill", FindInk(initial, 100, 0, 200, 100));
        LogInk(L"Glyph with em size 0", FindInk(initial, 200, 0, 300, 100));
        VerifyGlyphInk(arial, targetInk, c_glyphA, 40, 20, L"The filled glyph is drawn");
        VERIFY_ARE_EQUAL(0, FindInk(initial, 100, 0, 200, 100).count, L"A Glyphs without Fill draws nothing");
        VERIFY_ARE_EQUAL(0, FindInk(initial, 200, 0, 300, 100).count, L"A Glyphs with em size 0 draws nothing");

        RunOnUIThread([&]()
        {
            noFill->Fill = MakeBrush(0, 0, 0);
            zeroEm->FontRenderingEmSize = 40;
        });
        TestServices::WindowHelper->WaitForIdle();
        const Pixels completed = Capture(border);
        VerifyInkBoxShifted(targetInk, FindInk(completed, 100, 0, 200, 100), 100, L"The Glyphs draws the glyph once it has a Fill");
        VerifyInkBoxShifted(targetInk, FindInk(completed, 200, 0, 300, 100), 200, L"The Glyphs draws the glyph once it has an em size");

        RunOnUIThread([&]() { target->Indices = L"58"; });
        TestServices::WindowHelper->WaitForIdle();
        const InkBox wInk = FindInk(Capture(border), 0, 0, 100, 100);
        LogInk(L"Indices '58'", wInk);
        VerifyGlyphInk(arial, wInk, c_glyphW, 40, 20, L"The rendered Glyphs redraws the new glyph");

        RunOnUIThread([&]() { target->OriginX = 30; });
        TestServices::WindowHelper->WaitForIdle();
        const InkBox shiftedInk = FindInk(Capture(border), 0, 0, 100, 100);
        LogInk(L"OriginX 30", shiftedInk);
        VerifyInkBoxShifted(wInk, shiftedInk, 30, L"The rendered Glyphs redraws at the new OriginX");

        // One layout and render pass with invalid Indices (nothing is captured while they are invalid), then a valid glyph.
        RunOnUIThread([&]() { target->Indices = L"36x"; });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { target->Indices = L"36"; });
        TestServices::WindowHelper->WaitForIdle();
        const InkBox recoveredInk = FindInk(Capture(border), 0, 0, 100, 100);
        LogInk(L"Indices '36' after the invalid frame", recoveredInk);
        VerifyInkBoxShifted(targetInk, recoveredInk, 30, L"The Glyphs draws again after a frame with invalid Indices");
    }

    void GlyphsElementIntegrationTests::VerifyGlyphsFillColorAnimationRendersFinalColor()
    {
        // Catches: an independently animated Fill brush that is not reported for the Glyphs (the rendered glyph keeps
        // its old color) and an animation that does not hold its end value.
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);
        // With system animations off the animation would be a jump; force a real animation.
        RuntimeEnabledFeatureOverride enableGlobalAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);

        xaml_controls::Border^ border = nullptr;
        xaml_docs::Glyphs^ glyphs = nullptr;
        xaml_media::SolidColorBrush^ fill = nullptr;
        xaml_animation::Storyboard^ storyboard = nullptr;
        auto completed = std::make_shared<Event>();
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (storyboard != nullptr)
                    {
                        storyboard->Stop();
                    }
                    border = nullptr; glyphs = nullptr; fill = nullptr; storyboard = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            border = ref new xaml_controls::Border();
            border->Width = 200;
            border->Height = 100;
            border->Background = MakeBrush(255, 255, 255);
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->VerticalAlignment = xaml::VerticalAlignment::Top;
            auto canvas = ref new xaml_controls::Canvas();
            border->Child = canvas;
            glyphs = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='60' Indices='58'", true /*withFont*/, false /*withFill*/));
            fill = MakeBrush(255, 0, 0);
            glyphs->Fill = fill;
            xaml_controls::Canvas::SetLeft(glyphs, 20);
            xaml_controls::Canvas::SetTop(glyphs, 10);
            canvas->Children->Append(glyphs);
            TestServices::WindowHelper->WindowContent = border;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto isRed = [](unsigned char b, unsigned char g, unsigned char r, unsigned char a) { return a > 128 && r > 200 && g < 60 && b < 60; };
        auto isBlue = [](unsigned char b, unsigned char g, unsigned char r, unsigned char a) { return a > 128 && b > 200 && r < 60 && g < 60; };

        const Pixels before = Capture(border);
        const int redBefore = before.Count(0, 0, before.width, before.height, isRed);
        const int blueBefore = before.Count(0, 0, before.width, before.height, isBlue);
        LOG_OUTPUT(L"Before the animation: %d red, %d blue pixels", redBefore, blueBefore);
        VERIFY_IS_GREATER_THAN(redBefore, 0, L"The glyph is drawn red");
        VERIFY_ARE_EQUAL(0, blueBefore, L"Nothing is blue before the animation");

        RunOnUIThread([&]()
        {
            auto animation = ref new xaml_animation::ColorAnimation();
            animation->From = Microsoft::UI::Colors::Red;
            animation->To = Microsoft::UI::Colors::Blue;
            animation->Duration = xaml::DurationHelper::FromTimeSpan(wf::TimeSpan{ 3000000 }); // 300 ms
            animation->FillBehavior = xaml_animation::FillBehavior::HoldEnd;
            xaml_animation::Storyboard::SetTarget(animation, fill);
            xaml_animation::Storyboard::SetTargetProperty(animation, L"Color");
            storyboard = ref new xaml_animation::Storyboard();
            storyboard->Children->Append(animation);
            storyboard->Completed += ref new wf::EventHandler<Platform::Object^>([completed](Platform::Object^, Platform::Object^)
            {
                completed->Set();
            });
            storyboard->Begin();
        });
        VERIFY_IS_TRUE(completed->WaitForNoThrow(), L"The animation completed");
        TestServices::WindowHelper->WaitForIdle();

        ::Windows::UI::Color finalColor = {};
        RunOnUIThread([&]() { finalColor = fill->Color; });
        LOG_OUTPUT(L"Brush color after the animation: %u %u %u %u", static_cast<unsigned int>(finalColor.A),
            static_cast<unsigned int>(finalColor.R), static_cast<unsigned int>(finalColor.G), static_cast<unsigned int>(finalColor.B));
        VERIFY_ARE_EQUAL(255, static_cast<int>(finalColor.A));
        VERIFY_ARE_EQUAL(0, static_cast<int>(finalColor.R));
        VERIFY_ARE_EQUAL(0, static_cast<int>(finalColor.G));
        VERIFY_ARE_EQUAL(255, static_cast<int>(finalColor.B));

        const Pixels after = Capture(border);
        const int redAfter = after.Count(0, 0, after.width, after.height, isRed);
        const int blueAfter = after.Count(0, 0, after.width, after.height, isBlue);
        LOG_OUTPUT(L"After the animation: %d red, %d blue pixels", redAfter, blueAfter);
        VERIFY_IS_GREATER_THAN(blueAfter, 0, L"The glyph is drawn blue");
        VERIFY_ARE_EQUAL(0, redAfter, L"No red glyph pixel is left");
    }

    void GlyphsElementIntegrationTests::VerifyGlyphsRerenderAfterDeviceLost()
    {
        // Catches: a Glyphs whose drawing resources are released on device loss but never recreated (the glyph
        // disappears or cannot change any more after the device comes back).
        TestCleanupWrapper cleanup;
        if (TestServices::Utilities->IsMockDCompDisabled)
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Simulating a device loss needs MockDComp, which is disabled on this machine.");
            return;
        }
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        const ArialMetrics arial;
        VerifyArialGlyphIndices(arial);

        xaml_controls::Border^ border = nullptr;
        xaml_docs::Glyphs^ glyphs = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { border = nullptr; glyphs = nullptr; });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            border = ref new xaml_controls::Border();
            border->Width = 200;
            border->Height = 100;
            border->Background = MakeBrush(255, 255, 255);
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->VerticalAlignment = xaml::VerticalAlignment::Top;
            auto canvas = ref new xaml_controls::Canvas();
            border->Child = canvas;
            glyphs = LoadMarkup<xaml_docs::Glyphs>(GlyphsMarkup(L"FontRenderingEmSize='40' Indices='36'"));
            xaml_controls::Canvas::SetLeft(glyphs, 20);
            xaml_controls::Canvas::SetTop(glyphs, 20);
            canvas->Children->Append(glyphs);
            TestServices::WindowHelper->WindowContent = border;
        });
        TestServices::WindowHelper->WaitForIdle();

        const InkBox before = FindInk(Capture(border), 0, 0, 200, 100);
        LogInk(L"Before the device loss", before);
        VerifyGlyphInk(arial, before, c_glyphA, 40, 20, L"The glyph is drawn before the device loss");

        // No capture is in flight here: RenderTargetBitmap results were read back before the device loss.
        TestServices::WindowHelper->SimulateDeviceLost();
        TestServices::WindowHelper->WaitForIdle();

        const InkBox after = FindInk(Capture(border), 0, 0, 200, 100);
        LogInk(L"After the device loss", after);
        VerifyInkBoxShifted(before, after, 0, L"The same glyph is drawn after the device loss");

        RunOnUIThread([&]() { glyphs->Indices = L"58"; });
        TestServices::WindowHelper->WaitForIdle();
        const InkBox changed = FindInk(Capture(border), 0, 0, 200, 100);
        LogInk(L"Indices '58' after the device loss", changed);
        VerifyGlyphInk(arial, changed, c_glyphW, 40, 20, L"The Glyphs still redraws a new glyph after the device loss");
    }

} } } } } }
