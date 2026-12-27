// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>
#include "GestureEventArgsPositionIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <PublicApiCallStartStopObserver.h>
#include "TraceConsumerSession.h"
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Shapes;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace Microsoft::UI::Xaml::Tests::Foundation::Input::Gestures;

using namespace test_infra;

namespace
{
    constexpr double c_plainLeft = 40.0;
    constexpr double c_plainTop = 30.0;
    constexpr double c_scaledLeft = 120.0;
    constexpr double c_scaledTop = 100.0;
    constexpr double c_scale = 2.0;
    constexpr double c_tolerance = 0.01;

    // The elements the positions are taken relative to.
    struct Elements
    {
        Canvas^ canvas = nullptr;
        xaml_shapes::Rectangle^ plain = nullptr;
        xaml_shapes::Rectangle^ scaled = nullptr;
        xaml_shapes::Rectangle^ detached = nullptr;
    };

    struct PositionResults
    {
        bool collected = false;
        HRESULT windowHr = E_PENDING;
        HRESULT plainHr = E_PENDING;
        HRESULT scaledHr = E_PENDING;
        HRESULT detachedHr = E_PENDING;
        wf::Point window = { -1.0f, -1.0f };
        wf::Point plain = { -1.0f, -1.0f };
        wf::Point scaled = { -1.0f, -1.0f };
        wf::Point detached = { -1.0f, -1.0f };
        wf::Point plainOffset = { -1.0f, -1.0f };
        wf::Point scaledOffset = { -1.0f, -1.0f };
    };

    // Builds a window with a plain rectangle, a rectangle with a 2x render transform, and a rectangle that stays out of the tree.
    void CreateElements(Elements& elements)
    {
        elements.canvas = ref new Canvas();
        elements.canvas->Width = 400;
        elements.canvas->Height = 300;

        elements.plain = ref new xaml_shapes::Rectangle();
        elements.plain->Width = 50;
        elements.plain->Height = 50;
        elements.plain->Fill = ref new SolidColorBrush(Microsoft::UI::Colors::Red);
        Canvas::SetLeft(elements.plain, c_plainLeft);
        Canvas::SetTop(elements.plain, c_plainTop);

        elements.scaled = ref new xaml_shapes::Rectangle();
        elements.scaled->Width = 20;
        elements.scaled->Height = 20;
        elements.scaled->Fill = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);
        auto scale = ref new ScaleTransform();
        scale->ScaleX = c_scale;
        scale->ScaleY = c_scale;
        elements.scaled->RenderTransform = scale;
        Canvas::SetLeft(elements.scaled, c_scaledLeft);
        Canvas::SetTop(elements.scaled, c_scaledTop);

        elements.detached = ref new xaml_shapes::Rectangle();

        elements.canvas->Children->Append(elements.plain);
        elements.canvas->Children->Append(elements.scaled);
        TestServices::WindowHelper->WindowContent = elements.canvas;
    }

    // Reads GetPosition for the window, the in-tree elements and the detached element. Runs on the UI thread.
    template <class TArgs>
    PositionResults CollectPositions(TArgs^ args, const Elements& elements)
    {
        PositionResults results;

        // The window position of the elements' top-left corners, from the framework's own transform.
        results.plainOffset = elements.plain->TransformToVisual(nullptr)->TransformPoint({ 0.0f, 0.0f });
        results.scaledOffset = elements.scaled->TransformToVisual(nullptr)->TransformPoint({ 0.0f, 0.0f });

        auto read = [&](UIElement^ relativeTo, wf::Point& point, HRESULT& hr)
        {
            try
            {
                point = args->GetPosition(relativeTo);
                hr = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
        };
        read(nullptr, results.window, results.windowHr);
        read(elements.plain, results.plain, results.plainHr);
        read(elements.scaled, results.scaled, results.scaledHr);
        read(elements.detached, results.detached, results.detachedHr);
        results.collected = true;
        return results;
    }

    void VerifyNear(double expected, double actual, const wchar_t* what)
    {
        if (std::abs(expected - actual) >= c_tolerance)
        {
            LOG_OUTPUT(L"%s: expected %f, actual %f", what, expected, actual);
        }
        VERIFY_IS_TRUE(std::abs(expected - actual) < c_tolerance, what);
    }

    void VerifyPositions(const PositionResults& r)
    {
        VERIFY_IS_TRUE(r.collected);
        VERIFY_ARE_EQUAL(S_OK, r.windowHr);
        VERIFY_ARE_EQUAL(S_OK, r.plainHr);
        VERIFY_ARE_EQUAL(S_OK, r.scaledHr);
        VERIFY_ARE_EQUAL(S_OK, r.detachedHr);

        // The elements are offset inside the window, otherwise the relative positions below could not tell elements apart.
        VERIFY_IS_TRUE(r.plainOffset.X >= c_plainLeft && r.plainOffset.Y >= c_plainTop, L"The plain rectangle is offset in the window.");
        VERIFY_IS_TRUE(r.scaledOffset.X >= c_scaledLeft && r.scaledOffset.Y >= c_scaledTop, L"The scaled rectangle is offset in the window.");

        // The args carry no pointer, so their window position is the window origin.
        VerifyNear(0.0, r.window.X, L"window X");
        VerifyNear(0.0, r.window.Y, L"window Y");

        // The window origin in a plain element's space is the negative of the element's window offset.
        VerifyNear(-r.plainOffset.X, r.plain.X, L"plain X");
        VerifyNear(-r.plainOffset.Y, r.plain.Y, L"plain Y");

        // A render transform scales the element's space: the window origin is -offset / scale from the element's origin.
        VerifyNear(-r.scaledOffset.X / c_scale, r.scaled.X, L"scaled X");
        VerifyNear(-r.scaledOffset.Y / c_scale, r.scaled.Y, L"scaled Y");

        // An element that is not in the tree has no position in the window: the point is zero, not an error.
        VerifyNear(0.0, r.detached.X, L"detached X");
        VerifyNear(0.0, r.detached.Y, L"detached Y");
    }
}

bool GestureEventArgsPositionIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool GestureEventArgsPositionIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool GestureEventArgsPositionIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void GestureEventArgsPositionIntegrationTests::TappedEventArgsGetPositionIsRelativeToTheRequestedElement()
{
    TestCleanupWrapper cleanup;

    Elements elements;
    TappedRoutedEventArgs^ args = nullptr;
    PositionResults results;
    RunOnUIThread([&]()
    {
        CreateElements(elements);
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        args = ref new TappedRoutedEventArgs();
        results = CollectPositions(args, elements);
        args = nullptr;
        elements = Elements();
    });
    VerifyPositions(results);
}

void GestureEventArgsPositionIntegrationTests::DoubleTappedEventArgsGetPositionIsRelativeToTheRequestedElement()
{
    TestCleanupWrapper cleanup;

    Elements elements;
    DoubleTappedRoutedEventArgs^ args = nullptr;
    PositionResults results;
    RunOnUIThread([&]()
    {
        CreateElements(elements);
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        args = ref new DoubleTappedRoutedEventArgs();
        results = CollectPositions(args, elements);
        args = nullptr;
        elements = Elements();
    });
    VerifyPositions(results);
}

void GestureEventArgsPositionIntegrationTests::HoldingEventArgsGetPositionIsRelativeToTheRequestedElement()
{
    TestCleanupWrapper cleanup;

    Elements elements;
    HoldingRoutedEventArgs^ args = nullptr;
    PositionResults results;
    RunOnUIThread([&]()
    {
        CreateElements(elements);
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        args = ref new HoldingRoutedEventArgs();
        results = CollectPositions(args, elements);
        args = nullptr;
        elements = Elements();
    });
    VerifyPositions(results);
}

void GestureEventArgsPositionIntegrationTests::RightTappedEventArgsGetPositionIsRelativeToTheRequestedElement()
{
    TestCleanupWrapper cleanup;

    Elements elements;
    RightTappedRoutedEventArgs^ args = nullptr;
    PositionResults results;
    RunOnUIThread([&]()
    {
        CreateElements(elements);
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        args = ref new RightTappedRoutedEventArgs();
        results = CollectPositions(args, elements);
        args = nullptr;
        elements = Elements();
    });
    VerifyPositions(results);
}

void GestureEventArgsPositionIntegrationTests::GestureEventArgsGetPositionWritesPublicApiCallEvents()
{
    TestCleanupWrapper cleanup;

    TappedRoutedEventArgs^ tapped = nullptr;
    DoubleTappedRoutedEventArgs^ doubleTapped = nullptr;
    HoldingRoutedEventArgs^ holding = nullptr;
    RightTappedRoutedEventArgs^ rightTapped = nullptr;
    auto releaseOnUIThread = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                tapped = nullptr;
                doubleTapped = nullptr;
                holding = nullptr;
                rightTapped = nullptr;
            });
        }
        catch (...)
        {
        }
    });
    RunOnUIThread([&]()
    {
        tapped = ref new TappedRoutedEventArgs();
        doubleTapped = ref new DoubleTappedRoutedEventArgs();
        holding = ref new HoldingRoutedEventArgs();
        rightTapped = ref new RightTappedRoutedEventArgs();
    });

    // Each generated GetPosition writes a PublicApiCall start event (HR 0) when it is entered and a stop event with its
    // HRESULT when it returns, while the Xaml provider is enabled. The observer waits for both events of each call (matched by
    // their IsStart field), so each is pinned to the method and HRESULT.
    TraceConsumerSession traceSession(WINDOWS_UI_XAML_ETW_PROVIDER);
    TraceConsumer::EnableTracingByEventId(ApiFunctionCallStart_value);

    std::vector<std::pair<std::wstring, PublicApiCallObservation>> observations;
    const auto expectApiCallEvents = [&](const wchar_t* label, const wchar_t* methodName, HRESULT hr, const std::function<void()>& action)
    {
        observations.emplace_back(label, ObservePublicApiCallStartAndStop(label, methodName, hr, action));
    };

    HRESULT tappedHr = E_PENDING;
    HRESULT doubleTappedHr = E_PENDING;
    HRESULT holdingHr = E_PENDING;
    HRESULT rightTappedHr = E_PENDING;
    expectApiCallEvents(L"TappedRoutedEventArgs.GetPosition", L"TappedRoutedEventArgs_GetPosition", S_OK, [&]()
    {
        RunOnUIThread([&]()
        {
            try { tapped->GetPosition(nullptr); tappedHr = S_OK; } catch (Platform::Exception^ e) { tappedHr = e->HResult; }
        });
    });
    expectApiCallEvents(L"DoubleTappedRoutedEventArgs.GetPosition", L"DoubleTappedRoutedEventArgs_GetPosition", S_OK, [&]()
    {
        RunOnUIThread([&]()
        {
            try { doubleTapped->GetPosition(nullptr); doubleTappedHr = S_OK; } catch (Platform::Exception^ e) { doubleTappedHr = e->HResult; }
        });
    });
    expectApiCallEvents(L"HoldingRoutedEventArgs.GetPosition", L"HoldingRoutedEventArgs_GetPosition", S_OK, [&]()
    {
        RunOnUIThread([&]()
        {
            try { holding->GetPosition(nullptr); holdingHr = S_OK; } catch (Platform::Exception^ e) { holdingHr = e->HResult; }
        });
    });
    expectApiCallEvents(L"RightTappedRoutedEventArgs.GetPosition", L"RightTappedRoutedEventArgs_GetPosition", S_OK, [&]()
    {
        RunOnUIThread([&]()
        {
            try { rightTapped->GetPosition(nullptr); rightTappedHr = S_OK; } catch (Platform::Exception^ e) { rightTappedHr = e->HResult; }
        });
    });

    // From a thread without XAML each call fails with RPC_E_WRONG_THREAD, and its stop event carries that HRESULT.
    HRESULT tappedOffThreadHr = S_OK;
    HRESULT doubleTappedOffThreadHr = S_OK;
    HRESULT holdingOffThreadHr = S_OK;
    HRESULT rightTappedOffThreadHr = S_OK;
    expectApiCallEvents(L"TappedRoutedEventArgs.GetPosition (off the UI thread)", L"TappedRoutedEventArgs_GetPosition", RPC_E_WRONG_THREAD, [&]()
    {
        try { tapped->GetPosition(nullptr); } catch (Platform::Exception^ e) { tappedOffThreadHr = e->HResult; }
    });
    expectApiCallEvents(L"DoubleTappedRoutedEventArgs.GetPosition (off the UI thread)", L"DoubleTappedRoutedEventArgs_GetPosition", RPC_E_WRONG_THREAD, [&]()
    {
        try { doubleTapped->GetPosition(nullptr); } catch (Platform::Exception^ e) { doubleTappedOffThreadHr = e->HResult; }
    });
    expectApiCallEvents(L"HoldingRoutedEventArgs.GetPosition (off the UI thread)", L"HoldingRoutedEventArgs_GetPosition", RPC_E_WRONG_THREAD, [&]()
    {
        try { holding->GetPosition(nullptr); } catch (Platform::Exception^ e) { holdingOffThreadHr = e->HResult; }
    });
    expectApiCallEvents(L"RightTappedRoutedEventArgs.GetPosition (off the UI thread)", L"RightTappedRoutedEventArgs_GetPosition", RPC_E_WRONG_THREAD, [&]()
    {
        try { rightTapped->GetPosition(nullptr); } catch (Platform::Exception^ e) { rightTappedOffThreadHr = e->HResult; }
    });

    traceSession.Stop();

    VERIFY_ARE_EQUAL(S_OK, tappedHr);
    VERIFY_ARE_EQUAL(S_OK, doubleTappedHr);
    VERIFY_ARE_EQUAL(S_OK, holdingHr);
    VERIFY_ARE_EQUAL(S_OK, rightTappedHr);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, tappedOffThreadHr);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, doubleTappedOffThreadHr);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, holdingOffThreadHr);
    VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, rightTappedOffThreadHr);

    for (const auto& observation : observations)
    {
        const std::wstring startMessage = observation.first + L": start event with HR 0";
        const std::wstring stopMessage = observation.first + L": stop event with the call's HRESULT";
        VERIFY_IS_TRUE(observation.second.startObserved, startMessage.c_str());
        VERIFY_IS_TRUE(observation.second.stopObserved, stopMessage.c_str());
    }
}
