// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GeometryMathBoundaryTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

#include <cmath>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    namespace
    {
        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ";

        template <typename T>
        T^ LoadMarkup(const std::wstring& markup)
        {
            return safe_cast<T^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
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
    }

    bool GeometryMathBoundaryTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool GeometryMathBoundaryTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool GeometryMathBoundaryTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void GeometryMathBoundaryTests::VerifyLayoutRoundingSaturatesHugeNegativeOffset()
    {
        // Catches: a rounding helper that wraps (to a positive or near-zero offset) or produces a non-finite value for
        // offsets below the 32-bit range, a huge offset that leaks into the other axis, a limit applied to in-range
        // values, and the 32-bit limit applied when layout rounding is off.
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { root = nullptr; });
            }
            catch (...)
            {
            }
        });

        // Margins are integers in markup (locale independent). -2147483000 is not a float; its nearest float is
        // -2147483008, which is still above the int32 minimum.
        RunOnUIThread([&]()
        {
            root = LoadMarkup<xaml_controls::StackPanel>(std::wstring(L"<StackPanel") + c_xmlns + L"HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<Grid x:Name='rounded' Width='200' Height='100'>"
                L"<Border x:Name='hugeLeft' Width='10' Height='10' Margin='-3000000000,5,0,0' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Red'/>"
                L"<Border x:Name='hugeTop' Width='10' Height='10' Margin='5,-3000000000,0,0' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Red'/>"
                L"<Border x:Name='moderate' Width='10' Height='10' Margin='-1000,50,0,0' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Red'/>"
                L"<Border x:Name='inRange' Width='10' Height='10' Margin='-2147483000,60,0,0' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Red'/>"
                L"</Grid>"
                L"<Grid x:Name='unrounded' Width='200' Height='100' UseLayoutRounding='False'>"
                L"<Border x:Name='hugeLeftUnrounded' UseLayoutRounding='False' Width='10' Height='10' Margin='-3000000000,5,0,0' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Red'/>"
                L"</Grid>"
                L"</StackPanel>");
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Small offsets are integers and must be exact up to float noise. Offsets around 2^31 are only representable in
        // steps of 256 (one float ulp there), so they are compared within one ulp; the in-range margin (-2147483008)
        // and a saturated value at the bottom of the 32-bit range (-2147483648) still differ by 640.
        const float c_smallOffsetTolerance = 0.01f;
        const float c_hugeOffsetTolerance = 256.0f;
        // A huge negative margin must stay at least as far left/up as the largest in-range margin: a result above this
        // bound means the offset wrapped positive or was clamped toward zero.
        const float c_hugeNegativeBound = -2147483008.0f;

        struct Offset
        {
            const wchar_t* name;
            const wchar_t* parent;
            wf::Point value;
        };
        Offset offsets[] =
        {
            { L"hugeLeft", L"rounded", {} },
            { L"hugeTop", L"rounded", {} },
            { L"moderate", L"rounded", {} },
            { L"inRange", L"rounded", {} },
            { L"hugeLeftUnrounded", L"unrounded", {} },
        };
        RunOnUIThread([&]()
        {
            for (auto& o : offsets)
            {
                auto element = safe_cast<xaml::UIElement^>(root->FindName(ref new Platform::String(o.name)));
                auto parent = safe_cast<xaml::UIElement^>(root->FindName(ref new Platform::String(o.parent)));
                o.value = element->TransformToVisual(parent)->TransformPoint(wf::Point(0, 0));
            }
        });
        for (const auto& o : offsets)
        {
            LOG_OUTPUT(L"%s: offset (%.1f, %.1f)", o.name, o.value.X, o.value.Y);
        }

        auto verifyNear = [](float expected, float actual, float tolerance, const wchar_t* what)
        {
            VERIFY_IS_TRUE(std::isfinite(actual), what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(actual - expected), tolerance, what);
        };
        auto verifyHugeNegative = [&](float actual, const wchar_t* what)
        {
            VERIFY_IS_TRUE(std::isfinite(actual), what);
            VERIFY_IS_LESS_THAN_OR_EQUAL(actual, c_hugeNegativeBound, what);
        };

        verifyHugeNegative(offsets[0].value.X, L"hugeLeft X stays a huge negative offset");
        verifyNear(5.0f, offsets[0].value.Y, c_smallOffsetTolerance, L"hugeLeft Y is unaffected");
        verifyNear(5.0f, offsets[1].value.X, c_smallOffsetTolerance, L"hugeTop X is unaffected");
        verifyHugeNegative(offsets[1].value.Y, L"hugeTop Y stays a huge negative offset");
        verifyNear(-1000.0f, offsets[2].value.X, c_smallOffsetTolerance, L"moderate X");
        verifyNear(50.0f, offsets[2].value.Y, c_smallOffsetTolerance, L"moderate Y");
        verifyNear(-2147483008.0f, offsets[3].value.X, c_hugeOffsetTolerance, L"inRange X keeps its (float) margin");
        verifyNear(60.0f, offsets[3].value.Y, c_smallOffsetTolerance, L"inRange Y");
        verifyNear(-3000000000.0f, offsets[4].value.X, c_hugeOffsetTolerance, L"hugeLeftUnrounded X is not limited to the 32-bit range");
        verifyNear(5.0f, offsets[4].value.Y, c_smallOffsetTolerance, L"hugeLeftUnrounded Y");
    }

    void GeometryMathBoundaryTests::VerifyTinyDashArrayStrokeIsHitTestable()
    {
        // Catches: a sub-pixel dash pattern whose dashes collapse to zero length (no rectangle hit inside a dash), a
        // scaled pattern that loses its gaps, a stroke hit outside its thickness, and a hit test that ignores the dash
        // pattern altogether (the regular Line's gap would be hit).
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

        xaml_controls::Canvas^ canvas = nullptr;
        xaml_shapes::Line^ tiny = nullptr;
        xaml_shapes::Line^ regular = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { canvas = nullptr; tiny = nullptr; regular = nullptr; });
            }
            catch (...)
            {
            }
        });

        // Both lines are 4 px thick (y 48..52 and 148..152). The tiny pattern (0.01, 0.01) scaled by the thickness is a
        // sub-pixel 0.08 px pattern. The regular pattern (2, 2) is 8 px dash, 8 px gap starting at x 10:
        // x 90..98 and 106..114 are dashes, x 99..105 a gap.
        RunOnUIThread([&]()
        {
            canvas = LoadMarkup<xaml_controls::Canvas>(std::wstring(L"<Canvas") + c_xmlns + L"Width='200' Height='200'>"
                L"<Line x:Name='tiny' X1='10' Y1='50' X2='190' Y2='50' Stroke='Red' StrokeThickness='4'/>"
                L"<Line x:Name='regular' X1='10' Y1='150' X2='190' Y2='150' Stroke='Red' StrokeThickness='4' StrokeDashArray='2 2'/>"
                L"</Canvas>");
            tiny = safe_cast<xaml_shapes::Line^>(canvas->FindName(L"tiny"));
            // The fractional dash pattern is set in code so the test does not depend on locale-specific number parsing in markup.
            auto tinyDashes = ref new xaml_media::DoubleCollection();
            tinyDashes->Append(0.01);
            tinyDashes->Append(0.01);
            tiny->StrokeDashArray = tinyDashes;
            regular = safe_cast<xaml_shapes::Line^>(canvas->FindName(L"regular"));
            TestServices::WindowHelper->WindowContent = canvas;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct Probe
        {
            float x;
            float y;
            bool tinyHit;
            bool regularHit;
        };
        const Probe probes[] =
        {
            { 15.0f, 50.0f, true, false },
            { 100.0f, 50.0f, true, false },
            { 185.0f, 50.0f, true, false },
            { 100.0f, 48.5f, true, false },
            { 100.0f, 51.5f, true, false },
            { 100.0f, 46.0f, false, false },
            { 100.0f, 53.0f, false, false },
            { 100.0f, 58.0f, false, false },
            { 94.0f, 150.0f, false, true },
            { 110.0f, 150.0f, false, true },
            { 102.0f, 150.0f, false, false },
            { 94.0f, 158.0f, false, false },
        };

        struct Result
        {
            bool tiny;
            bool regular;
        };
        std::vector<Result> results;
        RunOnUIThread([&]()
        {
            const wf::Point origin = canvas->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0));
            for (const auto& probe : probes)
            {
                auto hits = xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(wf::Point(origin.X + probe.x, origin.Y + probe.y), canvas);
                results.push_back({ ContainsElement(hits, tiny), ContainsElement(hits, regular) });
            }
        });

        for (size_t i = 0; i < _countof(probes); i++)
        {
            LOG_OUTPUT(L"(%.1f, %.1f): tiny %d regular %d, expected %d %d", probes[i].x, probes[i].y,
                results[i].tiny ? 1 : 0, results[i].regular ? 1 : 0, probes[i].tinyHit ? 1 : 0, probes[i].regularHit ? 1 : 0);
            VERIFY_ARE_EQUAL(probes[i].tinyHit, results[i].tiny);
            VERIFY_ARE_EQUAL(probes[i].regularHit, results[i].regular);
        }

        // Point hit tests have a tolerance that covers the whole sub-pixel pattern; rectangle hit tests do not, so they
        // see the scaled pattern itself: it is stretched to the 0.1 px minimum pattern length with its 1:1 dash:gap ratio
        // kept, so from x 10 every 0.1 px a 0.05 px dash is followed by a 0.05 px gap. A 0.004 px square inside a dash
        // (x 100.02) hits the tiny line and one inside a gap (x 100.07) does not; dashes collapsed to zero length would
        // leave no hit for either square.
        struct RectProbe
        {
            float x;
            bool tinyHit;
        };
        const RectProbe rectProbes[] =
        {
            { 100.02f, true },
            { 100.07f, false },
        };
        std::vector<bool> rectResults;
        RunOnUIThread([&]()
        {
            const wf::Point origin = canvas->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0));
            for (const auto& probe : rectProbes)
            {
                auto hits = xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(wf::Rect(origin.X + probe.x, origin.Y + 50.0f, 0.004f, 0.004f), canvas, false);
                rectResults.push_back(ContainsElement(hits, tiny));
            }
        });
        for (size_t i = 0; i < _countof(rectProbes); i++)
        {
            LOG_OUTPUT(L"0.004 px square at (%.2f, 50): tiny %d, expected %d", rectProbes[i].x, rectResults[i] ? 1 : 0, rectProbes[i].tinyHit ? 1 : 0);
            VERIFY_ARE_EQUAL(rectProbes[i].tinyHit, static_cast<bool>(rectResults[i]));
        }
    }

} } } } } }
