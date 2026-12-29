// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>

#ifdef BUILD_WINDOWS
    #error "BUILD_WINDOWS must not be defined."
#endif

#include <cstdint>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input {

        // COM identity (IUnknown pointer) of a WinRT object, or 0 for null or when the identity cannot be queried.
        // Only meaningful while the object is alive. Does not throw.
        inline uintptr_t GetIdentity(Platform::Object^ object)
        {
            ::Microsoft::WRL::ComPtr<IUnknown> identity;
            if (object == nullptr || FAILED(reinterpret_cast<IInspectable*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
            {
                return 0;
            }
            return reinterpret_cast<uintptr_t>(identity.Get());
        }

        // Whether two references designate the same WinRT object, compared by COM identity. Two null references are the
        // same; a null and a non-null reference, or objects whose identity cannot be queried, are not. Does not throw.
        inline bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }
            const uintptr_t firstIdentity = GetIdentity(first);
            return firstIdentity != 0 && firstIdentity == GetIdentity(second);
        }

        // Returns a guard that releases the left mouse button at the given window point. Create it before pressing the
        // button, so the button is not left pressed for later tests if the test leaves early; release() the guard once
        // the test has released the button itself. The guard does not throw while the stack unwinds.
        inline auto ReleaseMouseOnExit(wf::Point point)
        {
            return wil::scope_exit([point]()
            {
                try
                {
                    ::test_infra::TestServices::InputHelper->MouseButtonUp(point, ::test_infra::MouseButton::Left);
                }
                catch (...)
                {
                }
            });
        }

        // Same as above, releasing the button over the center of the element.
        inline auto ReleaseMouseOnExit(xaml::FrameworkElement^ element)
        {
            return wil::scope_exit([element]()
            {
                try
                {
                    ::test_infra::TestServices::InputHelper->MouseButtonUp(element, 0, 0, ::test_infra::MouseButton::Left);
                }
                catch (...)
                {
                }
            });
        }

        // Must run on the UI thread. A top-left aligned rectangle of the given size and color.
        inline xaml_shapes::Rectangle^ CreateRectangle(double width, double height, ::Windows::UI::Color color)
        {
            auto rectangle = ref new xaml_shapes::Rectangle();
            rectangle->Width = width;
            rectangle->Height = height;
            rectangle->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            rectangle->VerticalAlignment = xaml::VerticalAlignment::Top;
            rectangle->Fill = ref new xaml_media::SolidColorBrush(color);
            return rectangle;
        }

        // Must run on the UI thread. Position of an element's origin in the ScrollViewer's coordinate space.
        inline wf::Point GetPositionInScrollViewer(xaml::UIElement^ element, xaml_controls::ScrollViewer^ scrollViewer)
        {
            return element->TransformToVisual(scrollViewer)->TransformPoint(wf::Point{ 0, 0 });
        }

        // Reads (and logs) the current view of the ScrollViewer from the test thread.
        inline void GetView(xaml_controls::ScrollViewer^ scrollViewer, double& horizontalOffset, double& verticalOffset, float& zoomFactor)
        {
            ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
            {
                horizontalOffset = scrollViewer->HorizontalOffset;
                verticalOffset = scrollViewer->VerticalOffset;
                zoomFactor = scrollViewer->ZoomFactor;
            });
            LOG_OUTPUT(L"View: HorizontalOffset=%f VerticalOffset=%f ZoomFactor=%f", horizontalOffset, verticalOffset, zoomFactor);
        }

        // Waits, for a bounded time, until the vertical offset of the ScrollViewer stops changing (three identical reads
        // 100 ms apart), verifies that it did, and returns it. Used where the final value is not known in advance.
        inline double WaitForStableVerticalOffset(xaml_controls::ScrollViewer^ scrollViewer)
        {
            double previous = -1.0;
            double current = -1.0;
            int identicalReads = 0;
            for (int attempt = 0; attempt < 50 && identicalReads < 3; ++attempt)
            {
                ::test_infra::TestServices::WindowHelper->WaitForIdle();
                ::Sleep(100);
                ::Microsoft::UI::Xaml::Tests::Common::RunOnUIThread([&]()
                {
                    current = scrollViewer->VerticalOffset;
                });
                identicalReads = (current == previous) ? identicalReads + 1 : 0;
                previous = current;
            }
            LOG_OUTPUT(L"VerticalOffset settled at %f (%d identical reads).", current, identicalReads);
            VERIFY_ARE_EQUAL(3, identicalReads);
            return current;
        }

    } }
} } } }
