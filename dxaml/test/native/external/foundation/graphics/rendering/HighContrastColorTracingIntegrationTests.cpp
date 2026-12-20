// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "HighContrastColorTracingIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include "ETWWaiterProxy.h"
#include "TraceConsumerSession.h"
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    // The provider that Xaml's TraceLogging events (such as XAMLHCColor) are written to.
    constexpr GUID c_xamlTelemetryProvider = { 0x2dc72f6e, 0xe4d1, 0x5f58, { 0x32, 0x45, 0x09, 0xa4, 0x24, 0x37, 0x99, 0xdd } };

    constexpr int c_waitMs = 10000;

    // Colors no high contrast theme uses.
    constexpr uint32_t c_notASystemColor = 0xFF123456;
    constexpr uint32_t c_otherNotASystemColor = 0xFF123457;
    constexpr uint32_t c_markerColor = 0xFF123458;
    constexpr uint32_t c_transparentColor = 0x00123459;

    Platform::String^ ColorToMarkup(uint32_t argb)
    {
        wchar_t text[16] = {};
        swprintf_s(text, L"#%08X", argb);
        return ref new Platform::String(text);
    }

    // Loads markup with one element that is given the color, as a panel background or as a control foreground, and
    // returns the color that the loaded element reports (0 when the markup did not load).
    uint32_t LoadMarkupWithColor(bool background, uint32_t argb)
    {
        Platform::String^ markup = background
            ? L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Grid Background='" + ColorToMarkup(argb) + L"'/></Grid>"
            : L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Button Foreground='" + ColorToMarkup(argb) + L"'/></Grid>";
        try
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(markup));
            xaml_media::Brush^ brush = background
                ? safe_cast<xaml_controls::Grid^>(root->Children->GetAt(0))->Background
                : safe_cast<xaml_controls::Button^>(root->Children->GetAt(0))->Foreground;
            auto solid = dynamic_cast<xaml_media::SolidColorBrush^>(brush);
            if (solid != nullptr)
            {
                const auto color = solid->Color;
                return (static_cast<uint32_t>(color.A) << 24) | (static_cast<uint32_t>(color.R) << 16) | (static_cast<uint32_t>(color.G) << 8) | color.B;
            }
        }
        catch (Platform::Exception^ e)
        {
            WEX::Logging::Log::Error(WEX::Common::String().Format(L"Loading the markup failed with 0x%08X", e->HResult));
        }
        return 0;
    }

    struct ColorTrace
    {
        bool traced = false;
        uint32_t loadedColor = 0;
    };

    // Loads markup with the color while waiting for an XAMLHCColor event that carries it. The color is unique to the
    // case within the test, so other Xaml activity in the process does not match.
    ColorTrace TraceColor(const wchar_t* name, bool background, uint32_t argb)
    {
        wchar_t criteria[64] = {};
        swprintf_s(criteria, L"@rgbValue=%u and @IsBackground='%s'", argb, background ? L"true" : L"false");

        ColorTrace result;
        {
            ETWWaiterProxy waiter;
            waiter.Start(c_xamlTelemetryProvider, ref new Platform::String(L"XAMLHCColor"), ref new Platform::String(criteria));
            RunOnUIThread([&]()
            {
                result.loadedColor = LoadMarkupWithColor(background, argb);
            });
            try
            {
                waiter.WaitFor(c_waitMs);
                result.traced = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Waiting for the event failed with 0x%08X", e->HResult);
            }
        }
        LOG_OUTPUT(L"%s (%s %08X): XAMLHCColor %s", name, background ? L"background" : L"foreground", argb, result.traced ? L"observed" : L"NOT observed");
        return result;
    }

    // Loads markup with colors the theme allows (no trace expected) and then one it does not allow (one trace expected),
    // while the trace consumer counts the XAMLHCColor events of this process. Events are counted by name, so the count
    // proves that the allowed colors were not traced and that the consumer sees the event at all.
    bool OnlyTheMarkerColorIsTraced(const std::vector<std::pair<bool, uint32_t>>& allowedColors)
    {
        TraceConsumerSession countingSession;
        TraceConsumer::BeginCountingForCurrentProcess();
        for (const auto& allowed : allowedColors)
        {
            RunOnUIThread([&]()
            {
                LoadMarkupWithColor(allowed.first, allowed.second);
            });
        }
        RunOnUIThread([&]()
        {
            LoadMarkupWithColor(true, c_markerColor);
        });
        countingSession.Stop();

        try
        {
            TraceConsumer::VerifyEventTraced(L"XAMLHCColor", 1);
            return true;
        }
        catch (Platform::Exception^ e)
        {
            LOG_OUTPUT(L"XAMLHCColor was not traced exactly once: 0x%08X", e->HResult);
            return false;
        }
    }
}

bool HighContrastColorTracingIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool HighContrastColorTracingIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool HighContrastColorTracingIntegrationTests::TestCleanup()
{
    TestServices::ThemingHelper->HighContrastTheme = HighContrastTheme::None;
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}


void HighContrastColorTracingIntegrationTests::HighContrastBlackTracesMarkupColorsThatAreNotSystemColors()
{
    TestCleanupWrapper cleanup;
    TraceConsumerSession traceSession;
    TestServices::ThemingHelper->HighContrastTheme = HighContrastTheme::Black;

    // Black is the one allowed background; black, white, green and yellow are the allowed foregrounds.
    const ColorTrace background = TraceColor(L"background that is no system color", true, c_notASystemColor);
    const ColorTrace whiteBackground = TraceColor(L"white background", true, 0xFFFFFFFF);
    const ColorTrace foreground = TraceColor(L"foreground that is no system color", false, c_otherNotASystemColor);
    const ColorTrace redForeground = TraceColor(L"red foreground", false, 0xFFFF0000);

    traceSession.Stop();
    VERIFY_ARE_EQUAL(c_notASystemColor, background.loadedColor, L"The markup gave the background this color");
    VERIFY_IS_TRUE(background.traced, L"A background that is no system color is traced");
    VERIFY_ARE_EQUAL(0xFFFFFFFF, whiteBackground.loadedColor);
    VERIFY_IS_TRUE(whiteBackground.traced, L"White is not the background of this theme");
    VERIFY_ARE_EQUAL(c_otherNotASystemColor, foreground.loadedColor, L"The markup gave the foreground this color");
    VERIFY_IS_TRUE(foreground.traced, L"A foreground that is no system color is traced");
    VERIFY_ARE_EQUAL(0xFFFF0000, redForeground.loadedColor);
    VERIFY_IS_TRUE(redForeground.traced, L"Red is not a foreground of this theme");

    // Negative control: the colors the theme allows (and a fully transparent one) are not traced.
    const bool onlyMarkerTraced = OnlyTheMarkerColorIsTraced({
        { true, 0xFF000000 }, { false, 0xFFFFFFFF }, { false, 0xFF3FF23F }, { false, 0xFFFFFF00 }, { false, 0xFF000000 }, { true, c_transparentColor } });
    VERIFY_IS_TRUE(onlyMarkerTraced, L"Only the color that is not allowed is traced");
}

void HighContrastColorTracingIntegrationTests::HighContrastWhiteTracesMarkupColorsThatAreNotSystemColors()
{
    TestCleanupWrapper cleanup;
    TraceConsumerSession traceSession;
    TestServices::ThemingHelper->HighContrastTheme = HighContrastTheme::White;

    // White is the one allowed background; black, white and the two link colors are the allowed foregrounds.
    const ColorTrace background = TraceColor(L"background that is no system color", true, c_notASystemColor);
    const ColorTrace blackBackground = TraceColor(L"black background", true, 0xFF000000);
    const ColorTrace foreground = TraceColor(L"foreground that is no system color", false, c_otherNotASystemColor);
    const ColorTrace greenForeground = TraceColor(L"green foreground", false, 0xFF3FF23F);

    traceSession.Stop();
    VERIFY_ARE_EQUAL(c_notASystemColor, background.loadedColor, L"The markup gave the background this color");
    VERIFY_IS_TRUE(background.traced, L"A background that is no system color is traced");
    VERIFY_ARE_EQUAL(0xFF000000, blackBackground.loadedColor);
    VERIFY_IS_TRUE(blackBackground.traced, L"Black is not the background of this theme");
    VERIFY_ARE_EQUAL(c_otherNotASystemColor, foreground.loadedColor, L"The markup gave the foreground this color");
    VERIFY_IS_TRUE(foreground.traced, L"A foreground that is no system color is traced");
    VERIFY_ARE_EQUAL(0xFF3FF23F, greenForeground.loadedColor);
    VERIFY_IS_TRUE(greenForeground.traced, L"Green is not a foreground of this theme");

    // Negative control: the colors the theme allows (and a fully transparent one) are not traced.
    const bool onlyMarkerTraced = OnlyTheMarkerColorIsTraced({
        { true, 0xFFFFFFFF }, { false, 0xFF000000 }, { false, 0xFFFFFFFF }, { false, 0xFF00009F }, { false, 0xFF600000 }, { true, c_transparentColor } });
    VERIFY_IS_TRUE(onlyMarkerTraced, L"Only the color that is not allowed is traced");
}

} } } } } }