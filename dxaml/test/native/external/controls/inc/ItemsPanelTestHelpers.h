// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <ControlHelper.h>
#include <functional>
#include <memory>
#include <cmath>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsPanelTestHelpers {

    // Rasterization scale of the element's XamlRoot (call on the UI thread).
    inline double LayoutScaleOf(xaml::UIElement^ element)
    {
        return (element != nullptr && element->XamlRoot != nullptr) ? element->XamlRoot->RasterizationScale : 1.0;
    }

    // Allowed deviation of a layout-derived value: none at scale 1; at a fractional rasterization scale layout rounding
    // may move each of the roundedValues layout values that went into it by up to 1/scale, plus a small margin because
    // the rounded DIP values are stored as floats (80.8f is 80.80000305...).
    inline double LayoutTolerance(double scale, int roundedValues = 1)
    {
        constexpr double c_floatMargin = 1e-3;
        return scale == 1.0 ? 0.0 : roundedValues / scale + c_floatMargin;
    }

    // Exact at scale 1; within LayoutTolerance otherwise. roundedValues counts every rounded layout value the expectation
    // accumulates: a stacked item's offset includes the rounded size of each element before it. Keep it as small as that
    // count allows so the tolerance stays far below the distances the callers discriminate between.
    inline void VerifyLayoutValue(double expected, double actual, double scale, int roundedValues = 1)
    {
        const double tolerance = LayoutTolerance(scale, roundedValues);
        if (tolerance == 0.0)
        {
            VERIFY_ARE_EQUAL(expected, actual);
        }
        else
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(expected - actual), tolerance);
        }
    }

    // Snap-points-changed events raised by one IScrollSnapPointsInfo sender (shared with the handlers by value).
    struct SnapEventLog
    {
        int horizontal = 0;
        int vertical = 0;
        int secondaryHorizontal = 0;
        int foreignSender = 0;
        Platform::WeakReference expectedSender;
    };

    // Handler that increments the given counter and counts senders other than log->expectedSender.
    template <typename TSender>
    wf::EventHandler<Platform::Object^>^ MakeSnapEventCounter(const std::shared_ptr<SnapEventLog>& log, int SnapEventLog::* counter)
    {
        return ref new wf::EventHandler<Platform::Object^>([log, counter](Platform::Object^ sender, Platform::Object^)
        {
            ++((*log).*counter);
            log->foreignSender += ::Microsoft::UI::Xaml::Tests::Common::ControlHelper::AreSameObject(sender, log->expectedSender.Resolve<TSender>()) ? 0 : 1;
        });
    }

    inline SnapEventLog SnapshotSnapEvents(const std::shared_ptr<SnapEventLog>& log)
    {
        SnapEventLog copy;
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]() { copy = *log; });
        return copy;
    }

    // Runs a change on the UI thread, waits for layout and verifies which snap-points-changed events it raised.
    inline void VerifySnapEventStep(
        const std::shared_ptr<SnapEventLog>& log,
        const wchar_t* step,
        const std::function<void()>& change,
        bool expectHorizontal,
        bool expectVertical,
        bool expectSecondaryHorizontal = false)
    {
        const auto before = SnapshotSnapEvents(log);
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]() { change(); });
        TestServices::WindowHelper->WaitForIdle();
        const auto after = SnapshotSnapEvents(log);
        LOG_OUTPUT(L"%s: horizontal %d -> %d, vertical %d -> %d, secondary horizontal %d -> %d", step,
            before.horizontal, after.horizontal, before.vertical, after.vertical, before.secondaryHorizontal, after.secondaryHorizontal);
        if (expectHorizontal) { VERIFY_IS_GREATER_THAN(after.horizontal, before.horizontal); }
        else { VERIFY_ARE_EQUAL(before.horizontal, after.horizontal); }
        if (expectVertical) { VERIFY_IS_GREATER_THAN(after.vertical, before.vertical); }
        else { VERIFY_ARE_EQUAL(before.vertical, after.vertical); }
        if (expectSecondaryHorizontal) { VERIFY_IS_GREATER_THAN(after.secondaryHorizontal, before.secondaryHorizontal); }
        else { VERIFY_ARE_EQUAL(before.secondaryHorizontal, after.secondaryHorizontal); }
        VERIFY_ARE_EQUAL(0, after.foreignSender);
    }

} } } } } }
