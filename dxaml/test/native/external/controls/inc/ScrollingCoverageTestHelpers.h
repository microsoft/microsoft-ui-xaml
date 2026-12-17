// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <SafeEventRegistration.h>
#include <TestEvent.h>
#include <cmath>
#include <limits>
#include <memory>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollingCoverageTestHelpers {

    // Snapshot of a ScrollViewer's view, read on the UI thread.
    struct ViewState
    {
        double horizontalOffset = 0.0;
        double verticalOffset = 0.0;
        float zoomFactor = 0.0f;
        double scrollableWidth = 0.0;
        double scrollableHeight = 0.0;
    };

    inline ViewState ReadView(xaml_controls::ScrollViewer^ scrollViewer)
    {
        ViewState state;
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            state.horizontalOffset = scrollViewer->HorizontalOffset;
            state.verticalOffset = scrollViewer->VerticalOffset;
            state.zoomFactor = scrollViewer->ZoomFactor;
            state.scrollableWidth = scrollViewer->ScrollableWidth;
            state.scrollableHeight = scrollViewer->ScrollableHeight;
        });
        return state;
    }

    // Loads markup as the window content and waits for layout. Returns the typed root (null if the cast fails).
    template <typename T>
    T^ LoadContent(Platform::String^ markup)
    {
        T^ root = nullptr;
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            root = dynamic_cast<T^>(xaml_markup::XamlReader::Load(markup));
            if (root != nullptr)
            {
                ::test_infra::TestServices::WindowHelper->WindowContent = root;
            }
        });
        ::test_infra::TestServices::WindowHelper->WaitForIdle();
        return root;
    }

    // Calls ChangeView on the UI thread and, when expectViewChanged is true, waits (bounded) for the final
    // (non-intermediate) ViewChanged. Returns ChangeView's result. The handler only touches the shared event.
    inline bool ChangeViewAndWait(
        xaml_controls::ScrollViewer^ scrollViewer,
        Platform::IBox<double>^ horizontalOffset,
        Platform::IBox<double>^ verticalOffset,
        Platform::IBox<float>^ zoomFactor,
        bool disableAnimation,
        bool expectViewChanged = true)
    {
        auto viewChanged = std::make_shared<::Microsoft::UI::Xaml::Tests::Common::Event>();
        auto registration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        bool accepted = false;
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            registration.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [viewChanged](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    if (!args->IsIntermediate)
                    {
                        viewChanged->Set();
                    }
                }));
            accepted = scrollViewer->ChangeView(horizontalOffset, verticalOffset, zoomFactor, disableAnimation);
        });
        if (expectViewChanged)
        {
            VERIFY_IS_TRUE(viewChanged->WaitForNoThrow(std::chrono::milliseconds(10000)));
        }
        ::test_infra::TestServices::WindowHelper->WaitForIdle();
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]() { registration.Detach(); });
        return accepted;
    }

    // Keyboard/mouse injection and keyboard focus need the test window in the foreground.
    inline void EnsureForegroundWindow()
    {
        if (!::test_infra::TestServices::Utilities->IsOneCore && !::test_infra::TestServices::WindowHelper->IsFocusedWindow)
        {
            ::test_infra::TestServices::WindowHelper->RestoreForegroundWindow();
        }
    }

    inline void VerifyNear(double expected, double actual, const wchar_t* what, double tolerance = 0.5)
    {
        LOG_OUTPUT(L"%s: expected %.4f actual %.4f", what, expected, actual);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(expected - actual), tolerance);
    }

    // UI thread only. Top-left of element in relativeTo's coordinates.
    inline wf::Point PositionIn(xaml::UIElement^ element, xaml::UIElement^ relativeTo)
    {
        return element->TransformToVisual(relativeTo)->TransformPoint(wf::Point(0, 0));
    }

    // UI thread only. Top of element in relativeTo's coordinates; NaN when element is not a UIElement (e.g. null).
    inline double TopIn(Platform::Object^ element, xaml::UIElement^ relativeTo)
    {
        auto uie = dynamic_cast<xaml::UIElement^>(element);
        return uie ? PositionIn(uie, relativeTo).Y : std::numeric_limits<double>::quiet_NaN();
    }

    // Test thread. Layout bounds of element in relativeTo's coordinates (empty when element is null).
    inline wf::Rect BoundsIn(xaml::FrameworkElement^ element, xaml::UIElement^ relativeTo)
    {
        wf::Rect bounds = {};
        ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
        {
            if (element != nullptr)
            {
                bounds = element->TransformToVisual(relativeTo)->TransformBounds(
                    wf::Rect(0, 0, static_cast<float>(element->ActualWidth), static_cast<float>(element->ActualHeight)));
            }
        });
        return bounds;
    }

    // UI thread only. Copy of a vector's current items.
    template <typename TVector>
    Platform::Array<Platform::Object^>^ Snapshot(TVector^ items)
    {
        auto copy = ref new Platform::Array<Platform::Object^>(items->Size);
        items->GetMany(0, copy);
        return copy;
    }

} } } } } }