// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CalendarViewChromeCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <collection.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <RuntimeEnabledFeatureOverride.h>
#include "CalendarHelper.h"
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::CalendarHelper;
using namespace test_infra;

namespace
{
    using DateTime = ::Windows::Foundation::DateTime;
    using Color = ::Windows::UI::Color;

// Every CalendarView brush property that the day item chrome reads.
#define CHROME_TEST_BRUSHES(X) \
    X(FocusBorderBrush) X(SelectedHoverBorderBrush) X(SelectedPressedBorderBrush) X(SelectedDisabledBorderBrush) \
    X(SelectedBorderBrush) X(HoverBorderBrush) X(PressedBorderBrush) X(TodaySelectedInnerBorderBrush) \
    X(BlackoutStrikethroughBrush) X(CalendarItemBorderBrush) X(BlackoutBackground) X(OutOfScopeBackground) \
    X(CalendarItemBackground) X(CalendarItemHoverBackground) X(CalendarItemPressedBackground) X(CalendarItemDisabledBackground) \
    X(TodayBackground) X(TodayBlackoutBackground) X(TodayHoverBackground) X(TodayPressedBackground) \
    X(TodayDisabledBackground) X(PressedForeground) X(TodayForeground) X(BlackoutForeground) \
    X(TodayBlackoutForeground) X(SelectedForeground) X(SelectedHoverForeground) X(SelectedPressedForeground) \
    X(SelectedDisabledForeground) X(OutOfScopeForeground) X(OutOfScopeHoverForeground) X(OutOfScopePressedForeground) \
    X(CalendarItemForeground) X(DisabledForeground)

    // Opaque, pairwise distinct colors, so a rendered pixel or a brush identifies the CalendarView property it came from.
    Color MakeDistinctColor(unsigned index)
    {
        return Microsoft::UI::ColorHelper::FromArgb(
            0xFF,
            static_cast<unsigned char>(30 + 6 * index),
            static_cast<unsigned char>(220 - 5 * index),
            static_cast<unsigned char>((index * 53) % 256));
    }

    // One unique brush per CalendarView brush property.
    struct ChromeBrushes
    {
#define CHROME_DECLARE_BRUSH(name) xaml_media::SolidColorBrush^ name = nullptr; Color name##Color{};
        CHROME_TEST_BRUSHES(CHROME_DECLARE_BRUSH)
#undef CHROME_DECLARE_BRUSH

        // Must run on the UI thread. The colors are kept so they can be compared on the test thread.
        void ApplyTo(xaml_controls::CalendarView^ calendarView)
        {
            unsigned index = 0;
#define CHROME_ASSIGN_BRUSH(name) \
            name##Color = MakeDistinctColor(index++); \
            name = ref new xaml_media::SolidColorBrush(name##Color); \
            calendarView->name = name;
            CHROME_TEST_BRUSHES(CHROME_ASSIGN_BRUSH)
#undef CHROME_ASSIGN_BRUSH
        }

        // Name of the CalendarView property that holds the brush, for the logs.
        const wchar_t* NameOf(xaml_media::Brush^ brush) const
        {
            if (brush == nullptr)
            {
                return L"(null)";
            }
#define CHROME_NAME_BRUSH(name) if (AreSameObject(brush, name)) { return L#name; }
            CHROME_TEST_BRUSHES(CHROME_NAME_BRUSH)
#undef CHROME_NAME_BRUSH
            return L"(not a CalendarView brush)";
        }

        void VerifyBrush(xaml_media::Brush^ actual, xaml_media::Brush^ expected, const wchar_t* what) const
        {
            LOG_OUTPUT(L"%s: expected %s, actual %s", what, NameOf(expected), NameOf(actual));
            VERIFY_IS_TRUE(AreSameObject(actual, expected));
        }
    };

    // The chrome of a day item adds its day number and label text blocks, its outer and inner borders and its blackout
    // strikethrough line as direct visual children of the item.
    struct ChromeParts
    {
        xaml_controls::TextBlock^ dayText = nullptr;
        xaml_controls::TextBlock^ labelText = nullptr;
        xaml_controls::Border^ outerBorder = nullptr;
        xaml_controls::Border^ innerBorder = nullptr;
        Microsoft::UI::Xaml::Shapes::Line^ strikethrough = nullptr;
        int borderCount = 0;
    };

    Platform::String^ DayNumberText(DateTime date)
    {
        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetDateTime(date);
        return ref new Platform::String(std::to_wstring(calendar->Day).c_str());
    }

    // Must run on the UI thread. The outer border is always inserted before the inner border.
    ChromeParts GetChromeParts(xaml_controls::CalendarViewDayItem^ item)
    {
        ChromeParts parts;
        VERIFY_IS_NOT_NULL(item);
        Platform::String^ dayText = DayNumberText(item->Date);
        const int count = xaml_media::VisualTreeHelper::GetChildrenCount(item);
        for (int i = 0; i < count; ++i)
        {
            auto child = xaml_media::VisualTreeHelper::GetChild(item, i);
            if (auto textBlock = dynamic_cast<xaml_controls::TextBlock^>(child))
            {
                if (textBlock->Text == dayText)
                {
                    parts.dayText = textBlock;
                }
                else
                {
                    parts.labelText = textBlock;
                }
            }
            else if (auto border = dynamic_cast<xaml_controls::Border^>(child))
            {
                ++parts.borderCount;
                if (parts.outerBorder == nullptr)
                {
                    parts.outerBorder = border;
                }
                else if (parts.innerBorder == nullptr)
                {
                    parts.innerBorder = border;
                }
            }
            else if (auto line = dynamic_cast<Microsoft::UI::Xaml::Shapes::Line^>(child))
            {
                parts.strikethrough = line;
            }
        }
        VERIFY_IS_NOT_NULL(parts.dayText);
        return parts;
    }

    DateTime GetToday()
    {
        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetToNow();
        return calendar->GetDateTime();
    }

    DateTime DayOfMonth(DateTime anchor, int day)
    {
        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetDateTime(anchor);
        calendar->Day = day;
        return calendar->GetDateTime();
    }

    DateTime FirstDayOfNextMonth(DateTime anchor)
    {
        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetDateTime(anchor);
        calendar->Day = 1;
        calendar->AddMonths(1);
        return calendar->GetDateTime();
    }

    // Days of today's month in the middle of the month that are not today.
    std::vector<DateTime> PickOtherDaysOfThisMonth(DateTime today, size_t count)
    {
        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetDateTime(today);
        const int todayDay = calendar->Day;
        std::vector<DateTime> days;
        for (int day = 9; day <= 20 && days.size() < count; ++day)
        {
            if (day != todayDay)
            {
                days.push_back(DayOfMonth(today, day));
            }
        }
        VERIFY_ARE_EQUAL(count, days.size());
        return days;
    }

    // Like PickOtherDaysOfThisMonth, but never the day a week before today. A keyboard-focused item's system focus
    // rectangle reaches into the item right below it, so no focused item may sit directly above today. The picked days
    // are in rows 1..3 of the month, so their focus rectangles are not clipped by the edges of the month view.
    std::vector<DateTime> PickFocusDaysOfThisMonth(DateTime today, size_t count)
    {
        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetDateTime(today);
        const int todayDay = calendar->Day;
        std::vector<DateTime> days;
        for (int day = 9; day <= 20 && days.size() < count; ++day)
        {
            if (day != todayDay && day != todayDay - 7)
            {
                days.push_back(DayOfMonth(today, day));
            }
        }
        VERIFY_ARE_EQUAL(count, days.size());
        return days;
    }

    struct Scene
    {
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Border^ away = nullptr;
        xaml_controls::CalendarView^ calendarView = nullptr;
    };

    // Must run on the UI thread. An en-US Gregorian CalendarView that shows the month of today, offset from the window
    // corner so the mouse can be parked on the 'away' border without hovering a day item.
    Scene CreateScene(DateTime today)
    {
        Scene scene;
        scene.root = ref new xaml_controls::Grid();
        scene.away = ref new xaml_controls::Border();
        scene.away->Width = 20;
        scene.away->Height = 20;
        scene.away->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        scene.away->VerticalAlignment = xaml::VerticalAlignment::Top;
        scene.away->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Gray);

        auto calendarView = ref new xaml_controls::CalendarView();
        calendarView->Language = L"en-US";
        calendarView->CalendarIdentifier = ::Windows::Globalization::CalendarIdentifiers::Gregorian;
        calendarView->FirstDayOfWeek = ::Windows::Globalization::DayOfWeek::Sunday;
        calendarView->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        calendarView->VerticalAlignment = xaml::VerticalAlignment::Top;
        calendarView->Margin = xaml::ThicknessHelper::FromLengths(40, 40, 0, 0);

        auto calendar = CreateEnUsGregorianCalendar();
        calendar->SetDateTime(today);
        calendar->AddDays(-62);
        calendarView->MinDate = calendar->GetDateTime();
        calendar->AddDays(124);
        calendarView->MaxDate = calendar->GetDateTime();
        calendarView->SetDisplayDate(today);

        scene.root->Children->Append(scene.away);
        scene.root->Children->Append(calendarView);
        scene.calendarView = calendarView;
        return scene;
    }

    void LoadScene(const Scene& scene)
    {
        RunOnUIThread([&]()
        {
            TestServices::WindowHelper->WindowContent = scene.root;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    // Must run on the UI thread.
    xaml_controls::CalendarViewDayItem^ FindDayItem(xaml_controls::CalendarView^ calendarView, DateTime date)
    {
        auto dayItems = ref new Platform::Collections::Vector<xaml_controls::CalendarViewDayItem^>();
        TreeHelper::GetVisualChildrenByType(calendarView, dayItems);
        for (auto dayItem : dayItems)
        {
            if (dayItem->Visibility == xaml::Visibility::Visible && IsSameEnUsGregorianDay(dayItem->Date, date))
            {
                return dayItem;
            }
        }
        LOG_OUTPUT(L"No realized day item for %s", FormatEnUsGregorian(L"shortdate", date)->Data());
        return nullptr;
    }

    // Pointer and focus state changes are applied while input is processed; poll the UI thread for them.
    bool WaitForUICondition(const std::function<bool()>& condition, ULONGLONG timeoutMs = 5000)
    {
        const ULONGLONG deadline = ::GetTickCount64() + timeoutMs;
        for (;;)
        {
            bool met = false;
            RunOnUIThread([&]()
            {
                met = condition();
            });
            if (met)
            {
                return true;
            }
            if (::GetTickCount64() > deadline)
            {
                LOG_OUTPUT(L"Condition not met within %llu ms.", timeoutMs);
                return false;
            }
            ::Sleep(50);
        }
    }

    // The injected button release is processed asynchronously; wait (bounded) until it has selected exactly the given
    // date. The caller still verifies the selection, so a release that selects nothing or another date fails there.
    void WaitForSingleSelectedDate(xaml_controls::CalendarView^ calendarView, DateTime date)
    {
        WaitForUICondition([&]()
        {
            auto selectedDates = calendarView->SelectedDates;
            return selectedDates->Size == 1u && IsSameEnUsGregorianDay(date, selectedDates->GetAt(0));
        });
    }

    void EnsureForegroundWindow()
    {
        if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
        {
            TestServices::WindowHelper->RestoreForegroundWindow();
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    // SetWindowSizeOverride alone keeps the host rasterization scale. The chrome rounds its lengths to physical pixels
    // whenever the scale is not 1, and the pixel tests sample DIP offsets, so pin the scale to 1. TestCleanupWrapper
    // removes the override.
    void SetWindowSizeAtScaleOne()
    {
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 560), 1.0f);
    }

    void ParkMouse(const Scene& scene)
    {
        TestServices::InputHelper->MoveMouse(scene.away);
        TestServices::WindowHelper->WaitForIdle();
    }

    // Switches the day item chrome to the square (non-rounded) rendering. The default test resources (XamlControlsResources)
    // enable the rounded rendering, and the chrome caches that choice until the resource dictionary caches are deleted.
    // The scope removes the content before it restores the feature and clears the cache again.
    class SquareChromeScope
    {
    public:
        SquareChromeScope()
            : m_override(std::make_unique<RuntimeEnabledFeatureOverride>(RuntimeFeatureBehavior::RuntimeEnabledFeature::DenyRoundedCalendarViewBaseItemChrome, true))
        {
            DeleteResourceDictionaryCaches();
        }

        // Each step has its own guard, so a failure in one still runs the others; in particular the resource dictionary
        // caches are always deleted, so the cached square chrome cannot leak into later tests.
        ~SquareChromeScope()
        {
            try
            {
                RunOnUIThread([]()
                {
                    TestServices::WindowHelper->WindowContent = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Removing the window content failed.");
            }

            try
            {
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Waiting for idle before restoring the rounded day item chrome failed.");
            }

            try
            {
                m_override.reset();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Restoring the rounded day item chrome feature failed.");
            }

            try
            {
                DeleteResourceDictionaryCaches();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Deleting the resource dictionary caches failed.");
            }
        }

        SquareChromeScope(const SquareChromeScope&) = delete;
        SquareChromeScope& operator=(const SquareChromeScope&) = delete;
        SquareChromeScope(SquareChromeScope&&) = delete;
        SquareChromeScope& operator=(SquareChromeScope&&) = delete;

    private:
        static void DeleteResourceDictionaryCaches()
        {
            RunOnUIThread([]()
            {
                TestServices::Utilities->DeleteResourceDictionaryCaches();
            });
        }

        std::unique_ptr<RuntimeEnabledFeatureOverride> m_override;
    };

    // Sets Application.FocusVisualKind and restores the previous kind.
    class FocusVisualKindScope
    {
    public:
        explicit FocusVisualKindScope(xaml::FocusVisualKind kind)
        {
            RunOnUIThread([&]()
            {
                m_previous = xaml::Application::Current->FocusVisualKind;
                xaml::Application::Current->FocusVisualKind = kind;
            });
        }

        void Set(xaml::FocusVisualKind kind)
        {
            RunOnUIThread([&]()
            {
                xaml::Application::Current->FocusVisualKind = kind;
            });
        }

        ~FocusVisualKindScope()
        {
            try
            {
                const auto previous = m_previous;
                RunOnUIThread([previous]()
                {
                    xaml::Application::Current->FocusVisualKind = previous;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Restoring Application.FocusVisualKind failed.");
            }
        }

        FocusVisualKindScope(const FocusVisualKindScope&) = delete;
        FocusVisualKindScope& operator=(const FocusVisualKindScope&) = delete;
        FocusVisualKindScope(FocusVisualKindScope&&) = delete;
        FocusVisualKindScope& operator=(FocusVisualKindScope&&) = delete;

    private:
        xaml::FocusVisualKind m_previous = xaml::FocusVisualKind::HighVisibility;
    };

    // Holds the left mouse button down on an element and always releases it.
    class MousePress
    {
    public:
        explicit MousePress(xaml::FrameworkElement^ element)
            : m_element(element)
        {
            TestServices::InputHelper->MouseButtonDown(m_element, 0, 0, MouseButton::Left);
            m_pressed = true;
        }

        void Release()
        {
            if (m_pressed)
            {
                m_pressed = false;
                TestServices::InputHelper->MouseButtonUp(m_element, 0, 0, MouseButton::Left);
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        ~MousePress()
        {
            try
            {
                Release();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the mouse button failed.");
            }
        }

        MousePress(const MousePress&) = delete;
        MousePress& operator=(const MousePress&) = delete;
        MousePress(MousePress&&) = delete;
        MousePress& operator=(MousePress&&) = delete;

    private:
        xaml::FrameworkElement^ m_element;
        bool m_pressed = false;
    };

    // Records the pointer events that reach an element, including events a handler already marked handled, so a test can
    // prove that fire-and-forget injected input was processed before it asserts the resulting state. The events are
    // shared with the handlers by value, and the handlers are removed on the UI thread when the probe goes away.
    class PointerEventProbe
    {
    public:
        explicit PointerEventProbe(xaml::UIElement^ element)
            : m_element(element)
        {
            auto entered = m_entered;
            auto exited = m_exited;
            auto pressed = m_pressed;
            RunOnUIThread([&]()
            {
                m_enteredHandler = ref new xaml_input::PointerEventHandler([entered](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { entered->Set(); });
                m_exitedHandler = ref new xaml_input::PointerEventHandler([exited](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { exited->Set(); });
                m_pressedHandler = ref new xaml_input::PointerEventHandler([pressed](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { pressed->Set(); });
                m_element->AddHandler(xaml::UIElement::PointerEnteredEvent, m_enteredHandler, true /*handledEventsToo*/);
                m_element->AddHandler(xaml::UIElement::PointerExitedEvent, m_exitedHandler, true /*handledEventsToo*/);
                m_element->AddHandler(xaml::UIElement::PointerPressedEvent, m_pressedHandler, true /*handledEventsToo*/);
            });
        }

        void WaitForEntered() { m_entered->WaitForDefault(); }
        void WaitForExited() { m_exited->WaitForDefault(); }
        void WaitForPressed() { m_pressed->WaitForDefault(); }

        ~PointerEventProbe()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    m_element->RemoveHandler(xaml::UIElement::PointerEnteredEvent, m_enteredHandler);
                    m_element->RemoveHandler(xaml::UIElement::PointerExitedEvent, m_exitedHandler);
                    m_element->RemoveHandler(xaml::UIElement::PointerPressedEvent, m_pressedHandler);
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Removing the pointer event handlers failed.");
            }
        }

        PointerEventProbe(const PointerEventProbe&) = delete;
        PointerEventProbe& operator=(const PointerEventProbe&) = delete;
        PointerEventProbe(PointerEventProbe&&) = delete;
        PointerEventProbe& operator=(PointerEventProbe&&) = delete;

    private:
        std::shared_ptr<Event> m_entered = std::make_shared<Event>();
        std::shared_ptr<Event> m_exited = std::make_shared<Event>();
        std::shared_ptr<Event> m_pressed = std::make_shared<Event>();
        xaml::UIElement^ m_element;
        xaml_input::PointerEventHandler^ m_enteredHandler = nullptr;
        xaml_input::PointerEventHandler^ m_exitedHandler = nullptr;
        xaml_input::PointerEventHandler^ m_pressedHandler = nullptr;
    };

    struct CapturedPixels
    {
        int width = 0;
        int height = 0;
        std::vector<unsigned char> bgra;

        // Premultiplied BGRA8; the colors used by these tests are opaque.
        Color At(int x, int y) const
        {
            Color color{};
            const bool inside = x >= 0 && y >= 0 && x < width && y < height;
            if (!inside)
            {
                LOG_OUTPUT(L"Pixel (%d, %d) is outside the %dx%d capture.", x, y, width, height);
            }
            VERIFY_IS_TRUE(inside);
            if (inside)
            {
                const size_t index = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
                color.B = bgra[index];
                color.G = bgra[index + 1];
                color.R = bgra[index + 2];
                color.A = bgra[index + 3];
            }
            return color;
        }

        // Verifies once that a rectangle lies inside the capture, so its pixels can be read with Raw().
        void VerifyContains(int x, int y, int rectWidth, int rectHeight) const
        {
            const bool inside = rectWidth > 0 && rectHeight > 0 && x >= 0 && y >= 0 && x + rectWidth <= width && y + rectHeight <= height;
            if (!inside)
            {
                LOG_OUTPUT(L"Rectangle (%d, %d) %dx%d is not inside the %dx%d capture.", x, y, rectWidth, rectHeight, width, height);
            }
            VERIFY_IS_TRUE(inside);
        }

        // Only for pixels inside a rectangle checked with VerifyContains.
        Color Raw(int x, int y) const
        {
            const size_t index = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;
            Color color{};
            color.B = bgra[index];
            color.G = bgra[index + 1];
            color.R = bgra[index + 2];
            color.A = bgra[index + 3];
            return color;
        }
    };

    // Renders an element with RenderTargetBitmap. The bitmap and buffer live in state shared with the completion handlers,
    // so they stay alive until both asynchronous operations have completed even if a wait times out.
    CapturedPixels CapturePixels(xaml::UIElement^ element)
    {
        struct CaptureState
        {
            xaml_media::Imaging::RenderTargetBitmap^ bitmap = nullptr;
            ::Windows::Storage::Streams::IBuffer^ buffer = nullptr;
            ::Windows::Foundation::AsyncStatus renderStatus = ::Windows::Foundation::AsyncStatus::Started;
            ::Windows::Foundation::AsyncStatus pixelsStatus = ::Windows::Foundation::AsyncStatus::Started;
            std::shared_ptr<Event> rendered = std::make_shared<Event>();
            std::shared_ptr<Event> pixelsRead = std::make_shared<Event>();
        };
        auto state = std::make_shared<CaptureState>();

        RunOnUIThread([state, element]()
        {
            state->bitmap = ref new xaml_media::Imaging::RenderTargetBitmap();
            auto action = state->bitmap->RenderAsync(element);
            action->Completed = ref new ::Windows::Foundation::AsyncActionCompletedHandler(
                [state](::Windows::Foundation::IAsyncAction^, ::Windows::Foundation::AsyncStatus status)
            {
                state->renderStatus = status;
                state->rendered->Set();
            });
        });
        state->rendered->WaitForDefault();
        VERIFY_ARE_EQUAL(static_cast<int>(::Windows::Foundation::AsyncStatus::Completed), static_cast<int>(state->renderStatus));

        RunOnUIThread([state]()
        {
            auto operation = state->bitmap->GetPixelsAsync();
            operation->Completed = ref new ::Windows::Foundation::AsyncOperationCompletedHandler<::Windows::Storage::Streams::IBuffer^>(
                [state](::Windows::Foundation::IAsyncOperation<::Windows::Storage::Streams::IBuffer^>^ completed, ::Windows::Foundation::AsyncStatus status)
            {
                state->pixelsStatus = status;
                if (status == ::Windows::Foundation::AsyncStatus::Completed)
                {
                    state->buffer = completed->GetResults();
                }
                state->pixelsRead->Set();
            });
        });
        state->pixelsRead->WaitForDefault();
        VERIFY_ARE_EQUAL(static_cast<int>(::Windows::Foundation::AsyncStatus::Completed), static_cast<int>(state->pixelsStatus));

        CapturedPixels pixels;
        RunOnUIThread([state, &pixels]()
        {
            pixels.width = state->bitmap->PixelWidth;
            pixels.height = state->bitmap->PixelHeight;
            pixels.bgra.resize(state->buffer->Length);
            auto reader = ::Windows::Storage::Streams::DataReader::FromBuffer(state->buffer);
            reader->ReadBytes(Platform::ArrayReference<unsigned char>(pixels.bgra.data(), static_cast<unsigned int>(pixels.bgra.size())));
        });
        VERIFY_ARE_EQUAL(static_cast<size_t>(pixels.width) * static_cast<size_t>(pixels.height) * 4, pixels.bgra.size());
        return pixels;
    }

    bool IsNear(Color actual, Color expected, int tolerance = 3)
    {
        return std::abs(actual.A - expected.A) <= tolerance &&
            std::abs(actual.R - expected.R) <= tolerance &&
            std::abs(actual.G - expected.G) <= tolerance &&
            std::abs(actual.B - expected.B) <= tolerance;
    }

    void VerifyPixel(const CapturedPixels& pixels, int x, int y, Color expected, const wchar_t* what, int tolerance = 3)
    {
        const Color actual = pixels.At(x, y);
        LOG_OUTPUT(L"%s at (%d, %d): expected #%02X%02X%02X%02X, actual #%02X%02X%02X%02X",
            what, x, y, expected.A, expected.R, expected.G, expected.B, actual.A, actual.R, actual.G, actual.B);
        VERIFY_IS_TRUE(IsNear(actual, expected, tolerance));
    }

    int ColorDistance(Color a, Color b)
    {
        return std::abs(a.R - b.R) + std::abs(a.G - b.G) + std::abs(a.B - b.B) + std::abs(a.A - b.A);
    }

    // Counts the pixels of a rectangle that are closer to the text color than to the background color, i.e. the pixels
    // of glyphs drawn over the background.
    int CountTextPixels(const CapturedPixels& pixels, int x, int y, int width, int height, Color text, Color background)
    {
        pixels.VerifyContains(x, y, width, height);
        int count = 0;
        for (int row = y; row < y + height; ++row)
        {
            for (int column = x; column < x + width; ++column)
            {
                const Color color = pixels.Raw(column, row);
                if (ColorDistance(color, text) < ColorDistance(color, background))
                {
                    ++count;
                }
            }
        }
        return count;
    }

    // Counts the pixels of the row segment [x, x + width) that have the given color.
    int CountRowPixels(const CapturedPixels& pixels, int x, int y, int width, Color expected)
    {
        pixels.VerifyContains(x, y, width, 1);
        int count = 0;
        for (int column = x; column < x + width; ++column)
        {
            if (IsNear(pixels.Raw(column, y), expected))
            {
                ++count;
            }
        }
        return count;
    }

    // Position of an item in the pixels captured from captureRoot (both at a rasterization scale of 1).
    struct ItemBox
    {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
    };

    // Must run on the UI thread.
    ItemBox GetItemBox(xaml::FrameworkElement^ item, xaml::UIElement^ captureRoot)
    {
        VERIFY_IS_NOT_NULL(item);
        const auto origin = item->TransformToVisual(captureRoot)->TransformPoint(::Windows::Foundation::Point(0, 0));
        ItemBox box;
        box.x = static_cast<int>(std::floor(origin.X + 0.01));
        box.y = static_cast<int>(std::floor(origin.Y + 0.01));
        box.width = static_cast<int>(item->ActualWidth);
        box.height = static_cast<int>(item->ActualHeight);
        return box;
    }

    // Captures the CalendarView and checks that the capture is at 1 pixel per DIP, so DIP offsets are pixel offsets.
    CapturedPixels CaptureCalendarView(xaml_controls::CalendarView^ calendarView)
    {
        auto pixels = CapturePixels(calendarView);
        double width = 0;
        RunOnUIThread([&]()
        {
            width = calendarView->ActualWidth;
        });
        LOG_OUTPUT(L"Captured %dx%d pixels for a CalendarView %.1f DIPs wide.", pixels.width, pixels.height, width);
        VERIFY_IS_TRUE(std::abs(pixels.width - width) <= 1.0);
        return pixels;
    }

    void VerifyThickness(xaml::Thickness actual, double left, double top, double right, double bottom, const wchar_t* what)
    {
        LOG_OUTPUT(L"%s: expected (%.4f, %.4f, %.4f, %.4f), actual (%.4f, %.4f, %.4f, %.4f)",
            what, left, top, right, bottom, actual.Left, actual.Top, actual.Right, actual.Bottom);
        VERIFY_IS_TRUE(std::abs(actual.Left - left) < 0.001);
        VERIFY_IS_TRUE(std::abs(actual.Top - top) < 0.001);
        VERIFY_IS_TRUE(std::abs(actual.Right - right) < 0.001);
        VERIFY_IS_TRUE(std::abs(actual.Bottom - bottom) < 0.001);
    }

    void VerifyCornerRadius(xaml::CornerRadius actual, double topLeft, double topRight, double bottomRight, double bottomLeft, const wchar_t* what)
    {
        LOG_OUTPUT(L"%s: expected (%.2f, %.2f, %.2f, %.2f), actual (%.2f, %.2f, %.2f, %.2f)",
            what, topLeft, topRight, bottomRight, bottomLeft, actual.TopLeft, actual.TopRight, actual.BottomRight, actual.BottomLeft);
        VERIFY_ARE_EQUAL(topLeft, actual.TopLeft);
        VERIFY_ARE_EQUAL(topRight, actual.TopRight);
        VERIFY_ARE_EQUAL(bottomRight, actual.BottomRight);
        VERIFY_ARE_EQUAL(bottomLeft, actual.BottomLeft);
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarView {

    bool CalendarViewChromeCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CalendarViewChromeCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifyRoundedChromeHoverBrushesFollowItemState()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        const auto days = PickOtherDaysOfThisMonth(today, 3);
        const DateTime normalDate = days[0];
        const DateTime selectedDate = days[1];
        const DateTime blackoutDate = days[2];
        const DateTime outOfScopeDate = FirstDayOfNextMonth(today);

        Scene scene;
        ChromeBrushes brushes;
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
            scene.calendarView->SelectedDates->Append(selectedDate);
        });
        LoadScene(scene);

        struct HoverCase
        {
            const wchar_t* name;
            DateTime date;
            xaml_controls::CalendarViewDayItem^ item;
            xaml_media::Brush^ restBackground;
            xaml_media::Brush^ restBorder;
            xaml_media::Brush^ restForeground;
            xaml_media::Brush^ hoverBackground;
            xaml_media::Brush^ hoverBorder;
            xaml_media::Brush^ hoverForeground;
            bool checkBorder;
        };
        std::vector<HoverCase> cases;

        RunOnUIThread([&]()
        {
            cases = {
                { L"normal", normalDate, nullptr,
                    brushes.CalendarItemBackground, brushes.CalendarItemBorderBrush, brushes.CalendarItemForeground,
                    brushes.CalendarItemHoverBackground, brushes.HoverBorderBrush, brushes.CalendarItemForeground, true },
                { L"selected", selectedDate, nullptr,
                    brushes.CalendarItemBackground, brushes.SelectedBorderBrush, brushes.SelectedForeground,
                    brushes.CalendarItemHoverBackground, brushes.SelectedHoverBorderBrush, brushes.SelectedHoverForeground, true },
                { L"blackout", blackoutDate, nullptr,
                    brushes.BlackoutBackground, brushes.CalendarItemBorderBrush, brushes.BlackoutForeground,
                    brushes.BlackoutBackground, brushes.CalendarItemBorderBrush, brushes.BlackoutForeground, true },
                { L"out-of-scope", outOfScopeDate, nullptr,
                    brushes.OutOfScopeBackground, brushes.CalendarItemBorderBrush, brushes.OutOfScopeForeground,
                    brushes.CalendarItemHoverBackground, brushes.HoverBorderBrush, brushes.OutOfScopeHoverForeground, true },
                { L"today", today, nullptr,
                    brushes.TodayBackground, nullptr, brushes.TodayForeground,
                    brushes.TodayHoverBackground, nullptr, brushes.TodayForeground, false },
            };
            for (auto& hoverCase : cases)
            {
                hoverCase.item = FindDayItem(scene.calendarView, hoverCase.date);
                VERIFY_IS_NOT_NULL(hoverCase.item);
            }
            cases[2].item->IsBlackout = true;
        });
        // A failed VERIFY inside RunOnUIThread only ends that callback; stop here instead of using missing items later.
        VERIFY_ARE_EQUAL(5u, static_cast<unsigned int>(cases.size()));
        for (const auto& hoverCase : cases)
        {
            VERIFY_IS_NOT_NULL(hoverCase.item);
        }
        TestServices::WindowHelper->WaitForIdle();
        ParkMouse(scene);

        const auto verifyBrushes = [&](const HoverCase& hoverCase, bool hovered)
        {
            RunOnUIThread([&]()
            {
                auto parts = GetChromeParts(hoverCase.item);
                LOG_OUTPUT(L"%s item, %s:", hoverCase.name, hovered ? L"hovered" : L"at rest");
                VERIFY_IS_NOT_NULL(parts.outerBorder);
                brushes.VerifyBrush(parts.outerBorder->Background, hovered ? hoverCase.hoverBackground : hoverCase.restBackground, L"background");
                if (hoverCase.checkBorder)
                {
                    brushes.VerifyBrush(parts.outerBorder->BorderBrush, hovered ? hoverCase.hoverBorder : hoverCase.restBorder, L"border");
                }
                brushes.VerifyBrush(parts.dayText->Foreground, hovered ? hoverCase.hoverForeground : hoverCase.restForeground, L"foreground");
            });
        };

        for (const auto& hoverCase : cases)
        {
            verifyBrushes(hoverCase, false /*hovered*/);

            // The probe proves the pointer reached the item, also for the blackout case whose brushes do not change.
            PointerEventProbe pointerEvents(hoverCase.item);
            TestServices::InputHelper->MoveMouse(hoverCase.item);
            pointerEvents.WaitForEntered();
            WaitForUICondition([&]()
            {
                auto parts = GetChromeParts(hoverCase.item);
                return AreSameObject(parts.dayText->Foreground, hoverCase.hoverForeground) &&
                    parts.outerBorder != nullptr && AreSameObject(parts.outerBorder->Background, hoverCase.hoverBackground);
            });
            verifyBrushes(hoverCase, true /*hovered*/);

            ParkMouse(scene);
            pointerEvents.WaitForExited();
            WaitForUICondition([&]()
            {
                auto parts = GetChromeParts(hoverCase.item);
                return AreSameObject(parts.dayText->Foreground, hoverCase.restForeground) &&
                    parts.outerBorder != nullptr && AreSameObject(parts.outerBorder->Background, hoverCase.restBackground);
            });
            verifyBrushes(hoverCase, false /*hovered*/);
        }

        LOG_OUTPUT(L"Without a CalendarItemBorderBrush a normal item has no border at rest; hovering gives it the hover border brush with the CalendarItemBorderThickness.");
        const HoverCase& normalCase = cases[0];
        RunOnUIThread([&]()
        {
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(1, 2, 3, 2);
            scene.calendarView->CalendarItemBorderBrush = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        const auto verifyOuterBorder = [&](bool hovered)
        {
            RunOnUIThread([&]()
            {
                auto parts = GetChromeParts(normalCase.item);
                LOG_OUTPUT(L"normal item without an item border brush, %s:", hovered ? L"hovered" : L"at rest");
                VERIFY_IS_NOT_NULL(parts.outerBorder);
                brushes.VerifyBrush(parts.outerBorder->Background, hovered ? brushes.CalendarItemHoverBackground : brushes.CalendarItemBackground, L"background");
                brushes.VerifyBrush(parts.outerBorder->BorderBrush, hovered ? brushes.HoverBorderBrush : nullptr, L"border");
                if (hovered)
                {
                    VerifyThickness(parts.outerBorder->BorderThickness, 1, 2, 3, 2, L"hovered border thickness");
                }
                else
                {
                    VerifyThickness(parts.outerBorder->BorderThickness, 0, 0, 0, 0, L"border thickness at rest");
                }
            });
        };
        verifyOuterBorder(false /*hovered*/);
        {
            PointerEventProbe pointerEvents(normalCase.item);
            TestServices::InputHelper->MoveMouse(normalCase.item);
            pointerEvents.WaitForEntered();
            WaitForUICondition([&]()
            {
                auto parts = GetChromeParts(normalCase.item);
                return parts.outerBorder != nullptr && AreSameObject(parts.outerBorder->BorderBrush, brushes.HoverBorderBrush);
            });
            verifyOuterBorder(true /*hovered*/);

            ParkMouse(scene);
            pointerEvents.WaitForExited();
            WaitForUICondition([&]()
            {
                auto parts = GetChromeParts(normalCase.item);
                return parts.outerBorder != nullptr && parts.outerBorder->BorderBrush == nullptr;
            });
            verifyOuterBorder(false /*hovered*/);
        }
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifyRoundedChromePressedBrushesForTodayAndOutOfScopeItems()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        const DateTime outOfScopeDate = FirstDayOfNextMonth(today);

        Scene scene;
        ChromeBrushes brushes;
        xaml_controls::CalendarViewDayItem^ todayItem = nullptr;
        xaml_controls::CalendarViewDayItem^ outOfScopeItem = nullptr;
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
        });
        LoadScene(scene);
        RunOnUIThread([&]()
        {
            todayItem = FindDayItem(scene.calendarView, today);
            outOfScopeItem = FindDayItem(scene.calendarView, outOfScopeDate);
            VERIFY_IS_NOT_NULL(todayItem);
            VERIFY_IS_NOT_NULL(outOfScopeItem);
            VERIFY_ARE_EQUAL(0u, scene.calendarView->SelectedDates->Size);
        });
        VERIFY_IS_NOT_NULL(todayItem);
        VERIFY_IS_NOT_NULL(outOfScopeItem);
        ParkMouse(scene);

        LOG_OUTPUT(L"Pressing the today item.");
        {
            MousePress press(todayItem);
            WaitForUICondition([&]()
            {
                auto parts = GetChromeParts(todayItem);
                return parts.outerBorder != nullptr && AreSameObject(parts.outerBorder->Background, brushes.TodayPressedBackground);
            });
            RunOnUIThread([&]()
            {
                auto parts = GetChromeParts(todayItem);
                VERIFY_IS_NOT_NULL(parts.outerBorder);
                brushes.VerifyBrush(parts.outerBorder->Background, brushes.TodayPressedBackground, L"pressed today background");
                brushes.VerifyBrush(parts.dayText->Foreground, brushes.TodayForeground, L"pressed today foreground");
                VERIFY_ARE_EQUAL(0u, scene.calendarView->SelectedDates->Size);
            });

            press.Release();
        }
        WaitForSingleSelectedDate(scene.calendarView, today);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Releasing the button selects today; the pointer still hovers it.");
            VERIFY_ARE_EQUAL(1u, scene.calendarView->SelectedDates->Size);
            VERIFY_IS_TRUE(IsSameEnUsGregorianDay(today, scene.calendarView->SelectedDates->GetAt(0)));
            auto parts = GetChromeParts(todayItem);
            brushes.VerifyBrush(parts.outerBorder->Background, brushes.TodayHoverBackground, L"released today background");
            brushes.VerifyBrush(parts.dayText->Foreground, brushes.TodayForeground, L"released today foreground");
        });

        ParkMouse(scene);
        LOG_OUTPUT(L"Pressing an out-of-scope item.");
        {
            MousePress press(outOfScopeItem);
            WaitForUICondition([&]()
            {
                auto parts = GetChromeParts(outOfScopeItem);
                return parts.outerBorder != nullptr && AreSameObject(parts.outerBorder->Background, brushes.CalendarItemPressedBackground);
            });
            RunOnUIThread([&]()
            {
                auto parts = GetChromeParts(outOfScopeItem);
                VERIFY_IS_NOT_NULL(parts.outerBorder);
                brushes.VerifyBrush(parts.outerBorder->Background, brushes.CalendarItemPressedBackground, L"pressed out-of-scope background");
                brushes.VerifyBrush(parts.outerBorder->BorderBrush, brushes.PressedBorderBrush, L"pressed out-of-scope border");
                brushes.VerifyBrush(parts.dayText->Foreground, brushes.OutOfScopePressedForeground, L"pressed out-of-scope foreground");

                LOG_OUTPUT(L"The today item is not affected by the press on another item.");
                auto todayParts = GetChromeParts(todayItem);
                brushes.VerifyBrush(todayParts.outerBorder->Background, brushes.TodayBackground, L"today background");
            });

            press.Release();
        }
        WaitForSingleSelectedDate(scene.calendarView, outOfScopeDate);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Releasing the button selects the out-of-scope date instead of today.");
            VERIFY_ARE_EQUAL(1u, scene.calendarView->SelectedDates->Size);
            VERIFY_IS_TRUE(IsSameEnUsGregorianDay(outOfScopeDate, scene.calendarView->SelectedDates->GetAt(0)));
        });
        ParkMouse(scene);

        LOG_OUTPUT(L"Pressing the selected item: the selected pressed foreground and border, the pressed background.");
        {
            MousePress press(outOfScopeItem);
            WaitForUICondition([&]()
            {
                return AreSameObject(GetChromeParts(outOfScopeItem).dayText->Foreground, brushes.SelectedPressedForeground);
            });
            RunOnUIThread([&]()
            {
                auto parts = GetChromeParts(outOfScopeItem);
                VERIFY_IS_NOT_NULL(parts.outerBorder);
                brushes.VerifyBrush(parts.dayText->Foreground, brushes.SelectedPressedForeground, L"selected+pressed foreground");
                brushes.VerifyBrush(parts.outerBorder->Background, brushes.CalendarItemPressedBackground, L"selected+pressed background");
                brushes.VerifyBrush(parts.outerBorder->BorderBrush, brushes.SelectedPressedBorderBrush, L"selected+pressed border");
                VERIFY_ARE_EQUAL(1u, scene.calendarView->SelectedDates->Size);
            });

            press.Release();
        }
        ParkMouse(scene);
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifyRoundedChromeTodayItemDecorations()
    {
        TestCleanupWrapper cleanup;
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        const auto otherDays = PickOtherDaysOfThisMonth(today, 2);
        const DateTime blackoutDate = otherDays[0];
        const DateTime selectedDate = otherDays[1];

        Scene scene;
        ChromeBrushes brushes;
        xaml_controls::CalendarViewDayItem^ todayItem = nullptr;
        xaml_controls::CalendarViewDayItem^ blackoutItem = nullptr;
        xaml_controls::CalendarViewDayItem^ selectedItem = nullptr;
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
            scene.calendarView->CalendarItemCornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);
            // The right border is thicker than the corner radius, so the inner radius on that side is clamped to 0.
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(3, 1, 12, 2);
        });
        LoadScene(scene);
        ParkMouse(scene);

        RunOnUIThread([&]()
        {
            todayItem = FindDayItem(scene.calendarView, today);
            blackoutItem = FindDayItem(scene.calendarView, blackoutDate);
            selectedItem = FindDayItem(scene.calendarView, selectedDate);
            VERIFY_IS_NOT_NULL(todayItem);
            VERIFY_IS_NOT_NULL(blackoutItem);
            VERIFY_IS_NOT_NULL(selectedItem);

            auto parts = GetChromeParts(todayItem);
            LOG_OUTPUT(L"Unselected today: only the outer border, with the CalendarItemCornerRadius.");
            VERIFY_ARE_EQUAL(1, parts.borderCount);
            VerifyCornerRadius(parts.outerBorder->CornerRadius, 10, 10, 10, 10, L"outer corner radius");

            scene.calendarView->SelectedDates->Append(today);
        });
        VERIFY_IS_NOT_NULL(todayItem);
        VERIFY_IS_NOT_NULL(blackoutItem);
        VERIFY_IS_NOT_NULL(selectedItem);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto parts = GetChromeParts(todayItem);
            LOG_OUTPUT(L"Selected today: an inner border with the TodaySelectedInnerBorderBrush inside the item border.");
            VERIFY_ARE_EQUAL(2, parts.borderCount);
            VERIFY_IS_NOT_NULL(parts.innerBorder);
            brushes.VerifyBrush(parts.innerBorder->BorderBrush, brushes.TodaySelectedInnerBorderBrush, L"inner border brush");
            VerifyThickness(parts.innerBorder->Margin, 3, 1, 12, 2, L"inner border margin");
            VerifyCornerRadius(parts.innerBorder->CornerRadius, 7, 0, 0, 7, L"inner corner radius");
            VerifyCornerRadius(parts.outerBorder->CornerRadius, 10, 10, 10, 10, L"outer corner radius");

            scene.calendarView->SelectedDates->Clear();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto parts = GetChromeParts(todayItem);
            LOG_OUTPUT(L"Deselected today: the inner border loses its brush, margin and reduced radius.");
            VERIFY_IS_NOT_NULL(parts.innerBorder);
            brushes.VerifyBrush(parts.innerBorder->BorderBrush, nullptr, L"inner border brush");
            VerifyThickness(parts.innerBorder->Margin, 0, 0, 0, 0, L"inner border margin");
            VerifyCornerRadius(parts.innerBorder->CornerRadius, 10, 10, 10, 10, L"inner corner radius");

            // Mirrored: now the left border is thicker than the corner radius.
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(12, 1, 3, 2);
            scene.calendarView->SelectedDates->Append(today);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto parts = GetChromeParts(todayItem);
            LOG_OUTPUT(L"Selected today with a left border thicker than the corner radius: the inner radius on the left side is clamped to 0.");
            VERIFY_ARE_EQUAL(2, parts.borderCount);
            brushes.VerifyBrush(parts.innerBorder->BorderBrush, brushes.TodaySelectedInnerBorderBrush, L"inner border brush");
            VerifyThickness(parts.innerBorder->Margin, 12, 1, 3, 2, L"inner border margin");
            VerifyCornerRadius(parts.innerBorder->CornerRadius, 0, 7, 7, 0, L"inner corner radius");
            VerifyCornerRadius(parts.outerBorder->CornerRadius, 10, 10, 10, 10, L"outer corner radius");

            scene.calendarView->SelectedDates->Clear();
            scene.calendarView->SelectedDates->Append(selectedDate);
            todayItem->IsBlackout = true;
            blackoutItem->IsBlackout = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Enabled blackout items: today is struck through with the today foreground, other days with the strikethrough brush.");
            auto todayParts = GetChromeParts(todayItem);
            auto blackoutParts = GetChromeParts(blackoutItem);
            VERIFY_IS_NOT_NULL(todayParts.strikethrough);
            VERIFY_IS_NOT_NULL(blackoutParts.strikethrough);
            brushes.VerifyBrush(todayParts.strikethrough->Stroke, brushes.TodayForeground, L"today strikethrough");
            brushes.VerifyBrush(blackoutParts.strikethrough->Stroke, brushes.BlackoutStrikethroughBrush, L"blackout strikethrough");
            LOG_OUTPUT(L"The blacked-out today's day number uses the today blackout foreground.");
            brushes.VerifyBrush(todayParts.dayText->Foreground, brushes.TodayBlackoutForeground, L"today+blackout foreground");
            brushes.VerifyBrush(blackoutParts.dayText->Foreground, brushes.BlackoutForeground, L"blackout foreground");
            brushes.VerifyBrush(GetChromeParts(selectedItem).dayText->Foreground, brushes.SelectedForeground, L"selected foreground");

            scene.calendarView->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Disabled blackout items: today keeps the today foreground, other days use the disabled foreground.");
            VERIFY_IS_FALSE(todayItem->IsEnabled);
            auto todayParts = GetChromeParts(todayItem);
            auto blackoutParts = GetChromeParts(blackoutItem);
            brushes.VerifyBrush(todayParts.strikethrough->Stroke, brushes.TodayForeground, L"disabled today strikethrough");
            brushes.VerifyBrush(blackoutParts.strikethrough->Stroke, brushes.DisabledForeground, L"disabled blackout strikethrough");
            brushes.VerifyBrush(todayParts.outerBorder->Background, brushes.TodayDisabledBackground, L"disabled today background");
            brushes.VerifyBrush(todayParts.dayText->Foreground, brushes.TodayForeground, L"disabled today foreground");
            LOG_OUTPUT(L"A disabled today has the selected disabled border; other disabled items have the disabled item background.");
            brushes.VerifyBrush(todayParts.outerBorder->BorderBrush, brushes.SelectedDisabledBorderBrush, L"disabled today border");
            VERIFY_IS_NOT_NULL(blackoutParts.outerBorder);
            brushes.VerifyBrush(blackoutParts.outerBorder->Background, brushes.CalendarItemDisabledBackground, L"disabled blackout background");
            brushes.VerifyBrush(blackoutParts.dayText->Foreground, brushes.DisabledForeground, L"disabled blackout foreground");

            LOG_OUTPUT(L"A disabled selected item uses the selected disabled foreground and border over the disabled item background.");
            auto selectedParts = GetChromeParts(selectedItem);
            VERIFY_IS_NOT_NULL(selectedParts.outerBorder);
            brushes.VerifyBrush(selectedParts.dayText->Foreground, brushes.SelectedDisabledForeground, L"disabled selected foreground");
            brushes.VerifyBrush(selectedParts.outerBorder->BorderBrush, brushes.SelectedDisabledBorderBrush, L"disabled selected border");
            brushes.VerifyBrush(selectedParts.outerBorder->Background, brushes.CalendarItemDisabledBackground, L"disabled selected background");

            selectedItem->IsBlackout = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // A disabled item uses the SelectedDisabledForeground whenever it is selected, blackout or not, so the
            // DisabledForeground proves that making the selected item blackout removed its selection in the chrome too.
            LOG_OUTPUT(L"A disabled selected item that becomes blackout loses its selection: disabled foreground, no selected border.");
            VERIFY_ARE_EQUAL(0u, scene.calendarView->SelectedDates->Size);
            auto parts = GetChromeParts(selectedItem);
            VERIFY_IS_NOT_NULL(parts.outerBorder);
            brushes.VerifyBrush(parts.dayText->Foreground, brushes.DisabledForeground, L"disabled blacked-out former selection foreground");
            brushes.VerifyBrush(parts.outerBorder->BorderBrush, brushes.CalendarItemBorderBrush, L"disabled blacked-out former selection border");
        });
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifyGroupLabelFollowsFirstOfMonthLabelProperties()
    {
        TestCleanupWrapper cleanup;
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        const DateTime firstOfMonth = DayOfMonth(today, 1);
        const DateTime secondOfMonth = DayOfMonth(today, 2);

        Scene scene;
        xaml_controls::CalendarViewDayItem^ firstItem = nullptr;
        xaml_controls::CalendarViewDayItem^ secondItem = nullptr;
        double dayFontSize = 0;
        xaml::HorizontalAlignment dayAlignment = xaml::HorizontalAlignment::Stretch;
        xaml::HorizontalAlignment newLabelAlignment = xaml::HorizontalAlignment::Right;
        xaml::Thickness dayMargin{};
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            scene.calendarView->IsGroupLabelVisible = true;
        });
        LoadScene(scene);

        RunOnUIThread([&]()
        {
            firstItem = FindDayItem(scene.calendarView, firstOfMonth);
            secondItem = FindDayItem(scene.calendarView, secondOfMonth);
            VERIFY_IS_NOT_NULL(firstItem);
            VERIFY_IS_NOT_NULL(secondItem);

            auto calendar = CreateEnUsGregorianCalendar();
            calendar->SetDateTime(firstOfMonth);
            Platform::String^ expectedLabel = calendar->MonthAsString(0);

            auto parts = GetChromeParts(firstItem);
            LOG_OUTPUT(L"The first day of the month shows the month label '%s'.", expectedLabel->Data());
            VERIFY_IS_NOT_NULL(parts.labelText);
            VERIFY_ARE_EQUAL(expectedLabel, parts.labelText->Text);
            VERIFY_ARE_EQUAL(1.0, parts.labelText->Opacity);
            VERIFY_ARE_EQUAL(scene.calendarView->FirstOfMonthLabelFontSize, parts.labelText->FontSize);

            auto secondParts = GetChromeParts(secondItem);
            LOG_OUTPUT(L"The second day of the month shows no label.");
            VERIFY_IS_TRUE(secondParts.labelText == nullptr || secondParts.labelText->Opacity == 0.0);

            dayFontSize = parts.dayText->FontSize;
            dayAlignment = parts.dayText->HorizontalAlignment;
            dayMargin = parts.dayText->Margin;
            VERIFY_ARE_EQUAL(scene.calendarView->DayItemFontSize, dayFontSize);
            newLabelAlignment = parts.labelText->HorizontalAlignment == xaml::HorizontalAlignment::Right ?
                xaml::HorizontalAlignment::Left : xaml::HorizontalAlignment::Right;

            VERIFY_ARE_NOT_EQUAL(23.0, scene.calendarView->FirstOfMonthLabelFontSize);
            scene.calendarView->FirstOfMonthLabelFontSize = 23;
        });
        VERIFY_IS_NOT_NULL(firstItem);
        VERIFY_IS_NOT_NULL(secondItem);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto parts = GetChromeParts(firstItem);
            LOG_OUTPUT(L"FirstOfMonthLabelFontSize changes only the label.");
            VERIFY_ARE_EQUAL(23.0, parts.labelText->FontSize);
            VERIFY_ARE_EQUAL(dayFontSize, parts.dayText->FontSize);

            scene.calendarView->HorizontalFirstOfMonthLabelAlignment = newLabelAlignment;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto parts = GetChromeParts(firstItem);
            LOG_OUTPUT(L"HorizontalFirstOfMonthLabelAlignment changes only the label.");
            VERIFY_ARE_EQUAL(newLabelAlignment, parts.labelText->HorizontalAlignment);
            VERIFY_ARE_EQUAL(dayAlignment, parts.dayText->HorizontalAlignment);

            scene.calendarView->FirstOfMonthLabelMargin = xaml::ThicknessHelper::FromLengths(1, 2, 3, 4);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto parts = GetChromeParts(firstItem);
            LOG_OUTPUT(L"FirstOfMonthLabelMargin changes only the label.");
            VerifyThickness(parts.labelText->Margin, 1, 2, 3, 4, L"label margin");
            VerifyThickness(parts.dayText->Margin, dayMargin.Left, dayMargin.Top, dayMargin.Right, dayMargin.Bottom, L"day text margin");
            VERIFY_ARE_EQUAL(23.0, parts.labelText->FontSize);
        });
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifyChromeLayoutRoundingAtFractionalScale()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 560), 1.5f);

        const DateTime today = GetToday();
        const DateTime normalDate = PickOtherDaysOfThisMonth(today, 1)[0];

        Scene scene;
        ChromeBrushes brushes;
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
            // None of these lengths is a whole number of physical pixels at a scale of 1.5.
            scene.calendarView->DayItemMargin = xaml::ThicknessHelper::FromLengths(1.2, 0.4, 0, 2.2);
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(1.2, 0.4, 2.2, 0.9);
            scene.calendarView->CalendarItemCornerRadius = xaml::CornerRadiusHelper::FromUniformRadius(10);
        });
        LoadScene(scene);
        ParkMouse(scene);

        RunOnUIThread([&]()
        {
            const double scale = scene.calendarView->XamlRoot->RasterizationScale;
            LOG_OUTPUT(L"RasterizationScale %.2f", scale);
            VERIFY_ARE_EQUAL(1.5, scale);

            auto item = FindDayItem(scene.calendarView, normalDate);
            VERIFY_IS_NOT_NULL(item);
            VERIFY_IS_TRUE(item->UseLayoutRounding);
            auto parts = GetChromeParts(item);
            VERIFY_IS_NOT_NULL(parts.outerBorder);

            // round(length * 1.5) / 1.5
            LOG_OUTPUT(L"The day number margin is rounded to whole physical pixels.");
            VerifyThickness(parts.dayText->Margin, 2.0 / 1.5, 1.0 / 1.5, 0, 3.0 / 1.5, L"day text margin");
            LOG_OUTPUT(L"The item border thickness is rounded to whole physical pixels.");
            VerifyThickness(parts.outerBorder->BorderThickness, 2.0 / 1.5, 1.0 / 1.5, 3.0 / 1.5, 1.0 / 1.5, L"outer border thickness");
            brushes.VerifyBrush(parts.outerBorder->BorderBrush, brushes.CalendarItemBorderBrush, L"outer border brush");

            scene.calendarView->SelectedDates->Append(today);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto todayItem = FindDayItem(scene.calendarView, today);
            VERIFY_IS_NOT_NULL(todayItem);
            auto parts = GetChromeParts(todayItem);
            VERIFY_IS_NOT_NULL(parts.innerBorder);
            LOG_OUTPUT(L"Selected today: the inner border sits inside the rounded item border thickness.");
            brushes.VerifyBrush(parts.innerBorder->BorderBrush, brushes.TodaySelectedInnerBorderBrush, L"inner border brush");
            VerifyThickness(parts.innerBorder->Margin, 2.0 / 1.5, 1.0 / 1.5, 3.0 / 1.5, 1.0 / 1.5, L"inner border margin");
            LOG_OUTPUT(L"The inner corner radius is the corner radius reduced by the rounded border thickness of that side.");
            const auto radius = parts.innerBorder->CornerRadius;
            LOG_OUTPUT(L"inner corner radius (%.4f, %.4f, %.4f, %.4f)", radius.TopLeft, radius.TopRight, radius.BottomRight, radius.BottomLeft);
            VERIFY_IS_TRUE(std::abs(radius.TopLeft - (10 - 2.0 / 1.5)) < 0.001);
            VERIFY_IS_TRUE(std::abs(radius.TopRight - (10 - 3.0 / 1.5)) < 0.001);
            VERIFY_IS_TRUE(std::abs(radius.BottomRight - (10 - 3.0 / 1.5)) < 0.001);
            VERIFY_IS_TRUE(std::abs(radius.BottomLeft - (10 - 2.0 / 1.5)) < 0.001);
        });
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifySquareChromeTextForegroundAndOpacityByState()
    {
        TestCleanupWrapper cleanup;
        SquareChromeScope squareChrome;
        EnsureForegroundWindow();
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        const auto days = PickOtherDaysOfThisMonth(today, 4);
        const DateTime normalDate = days[0];
        const DateTime selectedDate = days[1];
        const DateTime blackoutDate = days[2];
        const DateTime pressDate = days[3];
        const DateTime outOfScopeDate = FirstDayOfNextMonth(today);

        Scene scene;
        ChromeBrushes brushes;
        xaml_controls::CalendarViewDayItem^ normalItem = nullptr;
        xaml_controls::CalendarViewDayItem^ selectedItem = nullptr;
        xaml_controls::CalendarViewDayItem^ blackoutItem = nullptr;
        xaml_controls::CalendarViewDayItem^ pressItem = nullptr;
        xaml_controls::CalendarViewDayItem^ outOfScopeItem = nullptr;
        xaml_controls::CalendarViewDayItem^ todayItem = nullptr;
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
            // A 3 pixel item border makes the pressed state visible in the rendered border.
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(3, 3, 3, 3);
            // The app clears a brush the square chrome does not use; CalendarView keeps the app's value.
            scene.calendarView->CalendarItemHoverBackground = nullptr;
            scene.calendarView->SelectedDates->Append(selectedDate);
        });
        LoadScene(scene);
        ParkMouse(scene);

        bool hoverBackgroundStillCleared = false;
        RunOnUIThread([&]()
        {
            hoverBackgroundStillCleared = scene.calendarView->CalendarItemHoverBackground == nullptr;
            normalItem = FindDayItem(scene.calendarView, normalDate);
            selectedItem = FindDayItem(scene.calendarView, selectedDate);
            blackoutItem = FindDayItem(scene.calendarView, blackoutDate);
            pressItem = FindDayItem(scene.calendarView, pressDate);
            outOfScopeItem = FindDayItem(scene.calendarView, outOfScopeDate);
            todayItem = FindDayItem(scene.calendarView, today);
            VERIFY_IS_NOT_NULL(normalItem);
            VERIFY_IS_NOT_NULL(selectedItem);
            VERIFY_IS_NOT_NULL(blackoutItem);
            VERIFY_IS_NOT_NULL(pressItem);
            VERIFY_IS_NOT_NULL(outOfScopeItem);
            VERIFY_IS_NOT_NULL(todayItem);
        });
        LOG_OUTPUT(L"Applying the template keeps the CalendarItemHoverBackground the app cleared.");
        VERIFY_IS_TRUE(hoverBackgroundStillCleared);
        // A failed VERIFY inside RunOnUIThread only ends that callback; stop here instead of using missing items later.
        VERIFY_IS_NOT_NULL(normalItem);
        VERIFY_IS_NOT_NULL(selectedItem);
        VERIFY_IS_NOT_NULL(blackoutItem);
        VERIFY_IS_NOT_NULL(pressItem);
        VERIFY_IS_NOT_NULL(outOfScopeItem);
        VERIFY_IS_NOT_NULL(todayItem);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The square chrome draws its states itself: no border children.");
            VERIFY_ARE_EQUAL(0, GetChromeParts(normalItem).borderCount);
            VERIFY_ARE_EQUAL(0, GetChromeParts(todayItem).borderCount);

            blackoutItem->IsBlackout = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            brushes.VerifyBrush(GetChromeParts(normalItem).dayText->Foreground, brushes.CalendarItemForeground, L"normal");
            brushes.VerifyBrush(GetChromeParts(outOfScopeItem).dayText->Foreground, brushes.OutOfScopeForeground, L"out-of-scope");
            brushes.VerifyBrush(GetChromeParts(selectedItem).dayText->Foreground, brushes.SelectedForeground, L"selected");
            brushes.VerifyBrush(GetChromeParts(blackoutItem).dayText->Foreground, brushes.BlackoutForeground, L"blackout");
            brushes.VerifyBrush(GetChromeParts(todayItem).dayText->Foreground, brushes.TodayForeground, L"today");
            VERIFY_ARE_EQUAL(1.0, GetChromeParts(todayItem).dayText->Opacity);
            VERIFY_ARE_EQUAL(1.0, GetChromeParts(blackoutItem).dayText->Opacity);

            todayItem->IsBlackout = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A blacked-out today keeps the today foreground and is dimmed.");
            auto parts = GetChromeParts(todayItem);
            brushes.VerifyBrush(parts.dayText->Foreground, brushes.TodayForeground, L"today+blackout");
            LOG_OUTPUT(L"today+blackout opacity %.3f", parts.dayText->Opacity);
            VERIFY_IS_TRUE(std::abs(parts.dayText->Opacity - 0.4) < 0.001);
            VERIFY_ARE_EQUAL(1.0, GetChromeParts(blackoutItem).dayText->Opacity);
        });

        LOG_OUTPUT(L"Pressing an unselected item uses the pressed foreground.");
        {
            MousePress press(pressItem);
            WaitForUICondition([&]()
            {
                return AreSameObject(GetChromeParts(pressItem).dayText->Foreground, brushes.PressedForeground);
            });
            RunOnUIThread([&]()
            {
                brushes.VerifyBrush(GetChromeParts(pressItem).dayText->Foreground, brushes.PressedForeground, L"pressed");
            });
            press.Release();
        }
        WaitForSingleSelectedDate(scene.calendarView, pressDate);
        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Releasing selects the pressed date and deselects the previous one.");
            VERIFY_ARE_EQUAL(1u, scene.calendarView->SelectedDates->Size);
            VERIFY_IS_TRUE(IsSameEnUsGregorianDay(pressDate, scene.calendarView->SelectedDates->GetAt(0)));
            brushes.VerifyBrush(GetChromeParts(pressItem).dayText->Foreground, brushes.SelectedForeground, L"newly selected");
            brushes.VerifyBrush(GetChromeParts(selectedItem).dayText->Foreground, brushes.CalendarItemForeground, L"deselected");
        });

        LOG_OUTPUT(L"Pressing the selected item keeps the selected foreground (selected wins over pressed).");
        {
            ItemBox pressBox;
            RunOnUIThread([&]()
            {
                pressBox = GetItemBox(pressItem, scene.calendarView);
            });
            PointerEventProbe pointerEvents(pressItem);
            MousePress press(pressItem);
            pointerEvents.WaitForPressed();

            // The foreground does not change, so first prove that the item is pressed: the square chrome draws the
            // selected+pressed border.
            const int edgeX = pressBox.x + 1;
            const int edgeY = pressBox.y + pressBox.height / 2;
            CapturedPixels pixels;
            for (int attempt = 0; attempt < 5; ++attempt)
            {
                pixels = CaptureCalendarView(scene.calendarView);
                if (IsNear(pixels.At(edgeX, edgeY), brushes.SelectedPressedBorderBrushColor))
                {
                    break;
                }
                ::Sleep(100);
            }
            VerifyPixel(pixels, edgeX, edgeY, brushes.SelectedPressedBorderBrushColor, L"selected+pressed border");
            RunOnUIThread([&]()
            {
                brushes.VerifyBrush(GetChromeParts(pressItem).dayText->Foreground, brushes.SelectedForeground, L"selected+pressed");
            });
            press.Release();
        }
        ParkMouse(scene);

        RunOnUIThread([&]()
        {
            scene.calendarView->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Disabled: every item, including today, uses the disabled foreground.");
            VERIFY_IS_FALSE(todayItem->IsEnabled);
            brushes.VerifyBrush(GetChromeParts(todayItem).dayText->Foreground, brushes.DisabledForeground, L"disabled today");
            brushes.VerifyBrush(GetChromeParts(normalItem).dayText->Foreground, brushes.DisabledForeground, L"disabled normal");
            brushes.VerifyBrush(GetChromeParts(blackoutItem).dayText->Foreground, brushes.DisabledForeground, L"disabled blackout");
            brushes.VerifyBrush(GetChromeParts(outOfScopeItem).dayText->Foreground, brushes.DisabledForeground, L"disabled out-of-scope");

            scene.calendarView->IsEnabled = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        // A blackout date cannot be selected: making a selected item blackout removes its date from SelectedDates, and
        // selecting a blackout date fails. The square chrome ranks blackout above selected, so the foreground checks below
        // only confirm the blackout brush; SelectedDates and the rejected Append verify the selection contract
        // (VerifyRoundedChromeTodayItemDecorations proves that the chrome drops the selection).
        LOG_OUTPUT(L"A selected item that becomes blackout loses its selection and uses the blackout foreground.");
        RunOnUIThread([&]()
        {
            scene.calendarView->SelectedDates->Clear();
            scene.calendarView->SelectedDates->Append(normalDate);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            brushes.VerifyBrush(GetChromeParts(normalItem).dayText->Foreground, brushes.SelectedForeground, L"selected before blackout");
            normalItem->IsBlackout = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        HRESULT selectBlackoutResult = S_OK;
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0u, scene.calendarView->SelectedDates->Size);
            brushes.VerifyBrush(GetChromeParts(normalItem).dayText->Foreground, brushes.BlackoutForeground, L"selected item after blackout");

            try
            {
                scene.calendarView->SelectedDates->Append(normalDate);
            }
            catch (Platform::Exception^ e)
            {
                selectBlackoutResult = e->HResult;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Selecting the blackout date fails (0x%08X) and the item keeps the blackout foreground.", selectBlackoutResult);
            VERIFY_ARE_EQUAL(0u, scene.calendarView->SelectedDates->Size);
            brushes.VerifyBrush(GetChromeParts(normalItem).dayText->Foreground, brushes.BlackoutForeground, L"blackout after a rejected selection");
        });
        VERIFY_ARE_EQUAL(E_FAIL, selectBlackoutResult);

        LOG_OUTPUT(L"Pressing an out-of-scope item uses the pressed foreground (pressed wins over out-of-scope).");
        {
            MousePress press(outOfScopeItem);
            WaitForUICondition([&]()
            {
                return AreSameObject(GetChromeParts(outOfScopeItem).dayText->Foreground, brushes.PressedForeground);
            });
            RunOnUIThread([&]()
            {
                brushes.VerifyBrush(GetChromeParts(outOfScopeItem).dayText->Foreground, brushes.PressedForeground, L"pressed out-of-scope");
            });
            press.Release();
        }
        ParkMouse(scene);
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifySquareChromeRendersBackgroundsAndBorders()
    {
        TestCleanupWrapper cleanup;
        SquareChromeScope squareChrome;
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        const auto days = PickOtherDaysOfThisMonth(today, 4);
        const DateTime normalDate = days[0];
        const DateTime selectedDate = days[1];
        const DateTime ownBackgroundDate = days[2];
        const DateTime blackoutDate = days[3];
        const DateTime outOfScopeDate = FirstDayOfNextMonth(today);
        const Color ownBackgroundColor = Microsoft::UI::ColorHelper::FromArgb(0xFF, 0x12, 0x34, 0x56);

        Scene scene;
        ChromeBrushes brushes;
        struct Items
        {
            xaml_controls::CalendarViewDayItem^ normal = nullptr;
            xaml_controls::CalendarViewDayItem^ selected = nullptr;
            xaml_controls::CalendarViewDayItem^ ownBackground = nullptr;
            xaml_controls::CalendarViewDayItem^ blackout = nullptr;
            xaml_controls::CalendarViewDayItem^ outOfScope = nullptr;
            xaml_controls::CalendarViewDayItem^ today = nullptr;
        } items;
        struct Boxes
        {
            ItemBox normal, selected, ownBackground, blackout, outOfScope, today;
        } boxes;

        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
            scene.calendarView->SelectionMode = xaml_controls::CalendarViewSelectionMode::Multiple;
            // Thicker on the left and right than on the top and bottom, so horizontal and vertical offsets differ.
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(3, 1, 3, 1);
            scene.calendarView->SelectedDates->Append(selectedDate);
            scene.calendarView->SelectedDates->Append(today);
        });
        LoadScene(scene);
        ParkMouse(scene);

        const auto findItemsAndBoxes = [&]()
        {
            RunOnUIThread([&]()
            {
                auto cv = scene.calendarView;
                items.normal = FindDayItem(cv, normalDate);
                items.selected = FindDayItem(cv, selectedDate);
                items.ownBackground = FindDayItem(cv, ownBackgroundDate);
                items.blackout = FindDayItem(cv, blackoutDate);
                items.outOfScope = FindDayItem(cv, outOfScopeDate);
                items.today = FindDayItem(cv, today);
                VERIFY_IS_NOT_NULL(items.normal);
                VERIFY_IS_NOT_NULL(items.selected);
                VERIFY_IS_NOT_NULL(items.ownBackground);
                VERIFY_IS_NOT_NULL(items.blackout);
                VERIFY_IS_NOT_NULL(items.outOfScope);
                VERIFY_IS_NOT_NULL(items.today);
                boxes.normal = GetItemBox(items.normal, cv);
                boxes.selected = GetItemBox(items.selected, cv);
                boxes.ownBackground = GetItemBox(items.ownBackground, cv);
                boxes.blackout = GetItemBox(items.blackout, cv);
                boxes.outOfScope = GetItemBox(items.outOfScope, cv);
                boxes.today = GetItemBox(items.today, cv);
                LOG_OUTPUT(L"Normal item at (%d, %d), %dx%d", boxes.normal.x, boxes.normal.y, boxes.normal.width, boxes.normal.height);
                VERIFY_IS_TRUE(boxes.normal.width >= 20 && boxes.normal.height >= 20);
            });
        };
        findItemsAndBoxes();
        VERIFY_IS_NOT_NULL(items.normal);
        VERIFY_IS_NOT_NULL(items.selected);
        VERIFY_IS_NOT_NULL(items.ownBackground);
        VERIFY_IS_NOT_NULL(items.blackout);
        VERIFY_IS_NOT_NULL(items.outOfScope);
        VERIFY_IS_NOT_NULL(items.today);

        RunOnUIThread([&]()
        {
            items.ownBackground->Background = ref new xaml_media::SolidColorBrush(ownBackgroundColor);
            items.blackout->IsBlackout = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Offsets inside an item: the item border covers x in [0, 3) and y in [0, 1); the today+selected inner border is
        // 2 pixels wide inside it, x in [3, 5) and y in [1, 3).
        const auto edge = [](const ItemBox& box) { return std::make_pair(box.x + 1, box.y + box.height / 2); };
        const auto inner = [](const ItemBox& box) { return std::make_pair(box.x + 4, box.y + box.height / 2); };
        const auto interior = [](const ItemBox& box) { return std::make_pair(box.x + 8, box.y + 8); };

        {
            LOG_OUTPUT(L"State backgrounds under the item border.");
            auto pixels = CaptureCalendarView(scene.calendarView);
            auto p = interior(boxes.normal);
            VerifyPixel(pixels, p.first, p.second, brushes.CalendarItemBackgroundColor, L"normal interior");
            p = edge(boxes.normal);
            VerifyPixel(pixels, p.first, p.second, brushes.CalendarItemBorderBrushColor, L"normal border");
            p = interior(boxes.outOfScope);
            VerifyPixel(pixels, p.first, p.second, brushes.OutOfScopeBackgroundColor, L"out-of-scope interior");
            p = edge(boxes.outOfScope);
            VerifyPixel(pixels, p.first, p.second, brushes.CalendarItemBorderBrushColor, L"out-of-scope border");
            p = interior(boxes.blackout);
            VerifyPixel(pixels, p.first, p.second, brushes.CalendarItemBackgroundColor, L"blackout interior (square chrome has no blackout background)");
            p = interior(boxes.selected);
            VerifyPixel(pixels, p.first, p.second, brushes.CalendarItemBackgroundColor, L"selected interior");
            p = edge(boxes.selected);
            VerifyPixel(pixels, p.first, p.second, brushes.SelectedBorderBrushColor, L"selected border");

            LOG_OUTPUT(L"The item's own Background is drawn over the state background, under the border.");
            p = interior(boxes.ownBackground);
            VerifyPixel(pixels, p.first, p.second, ownBackgroundColor, L"own background interior");
            p = edge(boxes.ownBackground);
            VerifyPixel(pixels, p.first, p.second, brushes.CalendarItemBorderBrushColor, L"own background border");

            LOG_OUTPUT(L"Selected today: today background, no item border, inner border inside the border area.");
            p = interior(boxes.today);
            VerifyPixel(pixels, p.first, p.second, brushes.TodayBackgroundColor, L"today interior");
            p = inner(boxes.today);
            VerifyPixel(pixels, p.first, p.second, brushes.TodaySelectedInnerBorderBrushColor, L"today inner border");
            p = edge(boxes.today);
            VerifyPixel(pixels, p.first, p.second, brushes.TodayBackgroundColor, L"today edge");

            LOG_OUTPUT(L"The inner border is a 2 pixel ring right inside the item border thickness on every side.");
            const ItemBox& t = boxes.today;
            const int midX = t.x + t.width / 2;
            const int midY = t.y + t.height / 2;
            VerifyPixel(pixels, t.x + 2, midY, brushes.TodayBackgroundColor, L"left, inside the item border thickness");
            VerifyPixel(pixels, t.x + 3, midY, brushes.TodaySelectedInnerBorderBrushColor, L"left inner border, first pixel");
            VerifyPixel(pixels, t.x + 5, midY, brushes.TodayBackgroundColor, L"left, past the inner border");
            VerifyPixel(pixels, t.x + t.width - 6, midY, brushes.TodayBackgroundColor, L"right, before the inner border");
            VerifyPixel(pixels, t.x + t.width - 5, midY, brushes.TodaySelectedInnerBorderBrushColor, L"right inner border, first pixel");
            VerifyPixel(pixels, t.x + t.width - 4, midY, brushes.TodaySelectedInnerBorderBrushColor, L"right inner border, last pixel");
            VerifyPixel(pixels, t.x + t.width - 3, midY, brushes.TodayBackgroundColor, L"right, inside the item border thickness");
            VerifyPixel(pixels, midX, t.y, brushes.TodayBackgroundColor, L"top, inside the item border thickness");
            VerifyPixel(pixels, midX, t.y + 1, brushes.TodaySelectedInnerBorderBrushColor, L"top inner border, first pixel");
            VerifyPixel(pixels, midX, t.y + 2, brushes.TodaySelectedInnerBorderBrushColor, L"top inner border, last pixel");
            VerifyPixel(pixels, midX, t.y + 3, brushes.TodayBackgroundColor, L"top, past the inner border");
            VerifyPixel(pixels, midX, t.y + t.height - 4, brushes.TodayBackgroundColor, L"bottom, before the inner border");
            VerifyPixel(pixels, midX, t.y + t.height - 3, brushes.TodaySelectedInnerBorderBrushColor, L"bottom inner border, first pixel");
            VerifyPixel(pixels, midX, t.y + t.height - 2, brushes.TodaySelectedInnerBorderBrushColor, L"bottom inner border, last pixel");
            VerifyPixel(pixels, midX, t.y + t.height - 1, brushes.TodayBackgroundColor, L"bottom, inside the item border thickness");

            LOG_OUTPUT(L"The day numbers are drawn over the backgrounds.");
            const int normalText = CountTextPixels(pixels, boxes.normal.x + 6, boxes.normal.y + 4, boxes.normal.width - 12, boxes.normal.height - 8,
                brushes.CalendarItemForegroundColor, brushes.CalendarItemBackgroundColor);
            const int todayText = CountTextPixels(pixels, t.x + 6, t.y + 4, t.width - 12, t.height - 8,
                brushes.TodayForegroundColor, brushes.TodayBackgroundColor);
            LOG_OUTPUT(L"Text pixels: normal item %d, today item %d", normalText, todayText);
            VERIFY_IS_TRUE(normalText >= 8);
            VERIFY_IS_TRUE(todayText >= 8);
        }

        RunOnUIThread([&]()
        {
            scene.calendarView->SelectedDates->Clear();
            scene.calendarView->SelectedDates->Append(selectedDate);
            items.today->IsBlackout = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        {
            LOG_OUTPUT(L"Unselected blacked-out today: today blackout background and no inner border.");
            auto pixels = CaptureCalendarView(scene.calendarView);
            auto p = interior(boxes.today);
            VerifyPixel(pixels, p.first, p.second, brushes.TodayBlackoutBackgroundColor, L"today blackout interior");
            p = inner(boxes.today);
            VerifyPixel(pixels, p.first, p.second, brushes.TodayBlackoutBackgroundColor, L"today blackout inner area");
        }

        RunOnUIThread([&]()
        {
            scene.calendarView->CalendarItemBackground = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        {
            LOG_OUTPUT(L"Without a CalendarItemBackground the item interior shows what is behind the item.");
            auto pixels = CaptureCalendarView(scene.calendarView);
            const auto behind = pixels.At(boxes.normal.x - 1, boxes.normal.y + boxes.normal.height / 2);
            auto p = interior(boxes.normal);
            VerifyPixel(pixels, p.first, p.second, behind, L"normal interior without background");
            VERIFY_IS_FALSE(IsNear(behind, brushes.CalendarItemBackgroundColor));
            p = edge(boxes.normal);
            VerifyPixel(pixels, p.first, p.second, brushes.CalendarItemBorderBrushColor, L"normal border without background");
            p = interior(boxes.ownBackground);
            VerifyPixel(pixels, p.first, p.second, ownBackgroundColor, L"own background without CalendarItemBackground");
            p = interior(boxes.outOfScope);
            VerifyPixel(pixels, p.first, p.second, brushes.OutOfScopeBackgroundColor, L"out-of-scope interior");
        }
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifySquareChromeTodayPointerBorders()
    {
        TestCleanupWrapper cleanup;
        SquareChromeScope squareChrome;
        EnsureForegroundWindow();
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        Scene scene;
        ChromeBrushes brushes;
        xaml_controls::CalendarViewDayItem^ todayItem = nullptr;
        xaml_controls::Grid^ themeBrushes = nullptr;
        ItemBox box;
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(3, 3, 3, 3);
            // The square chrome takes the today hover and pressed border brushes from these theme resources.
            themeBrushes = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='2' Height='2' HorizontalAlignment='Right' VerticalAlignment='Bottom'>"
                L"  <Border Background='{ThemeResource SystemControlHighlightAltBaseMediumLowBrush}'/>"
                L"  <Border Background='{ThemeResource SystemControlHighlightAltBaseMediumBrush}'/>"
                L"</Grid>"));
            scene.root->Children->Append(themeBrushes);
        });
        LoadScene(scene);
        ParkMouse(scene);

        Color hoverBorder{};
        Color pressedBorder{};
        Color todayBackground{};
        RunOnUIThread([&]()
        {
            todayItem = FindDayItem(scene.calendarView, today);
            VERIFY_IS_NOT_NULL(todayItem);
            box = GetItemBox(todayItem, scene.calendarView);
            todayBackground = brushes.TodayBackgroundColor;

            // Composite of a theme brush over the opaque today background.
            const auto composite = [&](xaml::UIElement^ element)
            {
                auto brush = safe_cast<xaml_media::SolidColorBrush^>(safe_cast<xaml_controls::Border^>(element)->Background);
                const double alpha = brush->Color.A / 255.0 * brush->Opacity;
                const auto blend = [alpha](unsigned char source, unsigned char destination)
                {
                    return static_cast<unsigned char>(std::lround(alpha * source + (1.0 - alpha) * destination));
                };
                Color result = Microsoft::UI::ColorHelper::FromArgb(
                    0xFF, blend(brush->Color.R, todayBackground.R), blend(brush->Color.G, todayBackground.G), blend(brush->Color.B, todayBackground.B));
                LOG_OUTPUT(L"Theme brush #%02X%02X%02X%02X x %.2f over the today background gives #%02X%02X%02X",
                    brush->Color.A, brush->Color.R, brush->Color.G, brush->Color.B, brush->Opacity, result.R, result.G, result.B);
                return result;
            };
            hoverBorder = composite(themeBrushes->Children->GetAt(0));
            pressedBorder = composite(themeBrushes->Children->GetAt(1));
        });
        VERIFY_IS_NOT_NULL(todayItem);
        VERIFY_IS_FALSE(IsNear(hoverBorder, todayBackground));
        VERIFY_IS_FALSE(IsNear(pressedBorder, todayBackground));
        VERIFY_IS_FALSE(IsNear(hoverBorder, pressedBorder));

        const int edgeX = box.x + 1;
        const int edgeY = box.y + box.height / 2;
        const int interiorX = box.x + 8;
        const int interiorY = box.y + 8;

        {
            LOG_OUTPUT(L"At rest the today item has no border.");
            auto pixels = CaptureCalendarView(scene.calendarView);
            VerifyPixel(pixels, edgeX, edgeY, todayBackground, L"today edge at rest");
            VerifyPixel(pixels, interiorX, interiorY, todayBackground, L"today interior at rest");
        }

        const auto captureUntilEdgeIs = [&](Color expected)
        {
            CapturedPixels pixels;
            for (int attempt = 0; attempt < 5; ++attempt)
            {
                pixels = CaptureCalendarView(scene.calendarView);
                if (IsNear(pixels.At(edgeX, edgeY), expected, 4))
                {
                    break;
                }
                ::Sleep(100);
            }
            return pixels;
        };

        PointerEventProbe pointerEvents(todayItem);
        TestServices::InputHelper->MoveMouse(todayItem);
        pointerEvents.WaitForEntered();
        TestServices::WindowHelper->WaitForIdle();
        {
            LOG_OUTPUT(L"Hovered today item: today hover border.");
            auto pixels = captureUntilEdgeIs(hoverBorder);
            VerifyPixel(pixels, edgeX, edgeY, hoverBorder, L"today edge hovered", 4);
            VerifyPixel(pixels, interiorX, interiorY, todayBackground, L"today interior hovered");
        }

        {
            MousePress press(todayItem);
            pointerEvents.WaitForPressed();
            TestServices::WindowHelper->WaitForIdle();
            LOG_OUTPUT(L"Pressed today item: today pressed border.");
            auto pixels = captureUntilEdgeIs(pressedBorder);
            VerifyPixel(pixels, edgeX, edgeY, pressedBorder, L"today edge pressed", 4);
            VerifyPixel(pixels, interiorX, interiorY, todayBackground, L"today interior pressed");
            press.Release();
        }

        ParkMouse(scene);
        pointerEvents.WaitForExited();
        {
            LOG_OUTPUT(L"After the pointer leaves, the today item has no border again.");
            auto pixels = captureUntilEdgeIs(todayBackground);
            VerifyPixel(pixels, edgeX, edgeY, todayBackground, L"today edge after leave");
        }
    }

    void CalendarViewChromeCoverageIntegrationTests::VerifyChromeFocusVisualsHonorFocusVisualKind()
    {
        TestCleanupWrapper cleanup;
        SquareChromeScope squareChrome;
        FocusVisualKindScope focusVisualKind(xaml::FocusVisualKind::DottedLine);
        EnsureForegroundWindow();
        SetWindowSizeAtScaleOne();

        const DateTime today = GetToday();
        const auto days = PickFocusDaysOfThisMonth(today, 3);
        // Colors of the system (HighVisibility) focus rectangle, distinct from every CalendarView brush.
        const Color primaryColor = Microsoft::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0x00, 0xFF);
        const Color secondaryColor = Microsoft::UI::ColorHelper::FromArgb(0xFF, 0x00, 0x00, 0xFF);

        Scene scene;
        ChromeBrushes brushes;
        // Items 0..2 are days in the middle of the month, item 3 is today.
        const size_t todayIndex = 3;
        std::vector<xaml_controls::CalendarViewDayItem^> items(4);
        std::vector<ItemBox> boxes(4);
        RunOnUIThread([&]()
        {
            scene = CreateScene(today);
            brushes.ApplyTo(scene.calendarView);
            scene.calendarView->CalendarItemBorderThickness = xaml::ThicknessHelper::FromLengths(3, 3, 3, 3);
        });
        LoadScene(scene);
        ParkMouse(scene);

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scene.calendarView->UseSystemFocusVisuals);
            for (size_t i = 0; i < items.size(); ++i)
            {
                items[i] = FindDayItem(scene.calendarView, i == todayIndex ? today : days[i]);
                VERIFY_IS_NOT_NULL(items[i]);
                boxes[i] = GetItemBox(items[i], scene.calendarView);
                // The system focus rectangle has a 2 pixel primary ring right outside the item and a 1 pixel secondary
                // ring on the item's outermost pixels.
                items[i]->FocusVisualMargin = xaml::ThicknessHelper::FromUniformLength(-2);
                items[i]->FocusVisualPrimaryThickness = xaml::ThicknessHelper::FromUniformLength(2);
                items[i]->FocusVisualSecondaryThickness = xaml::ThicknessHelper::FromUniformLength(1);
                items[i]->FocusVisualPrimaryBrush = ref new xaml_media::SolidColorBrush(primaryColor);
                items[i]->FocusVisualSecondaryBrush = ref new xaml_media::SolidColorBrush(secondaryColor);
            }
        });
        for (const auto& item : items)
        {
            VERIFY_IS_NOT_NULL(item);
        }
        // The focus rectangle of a focused item reaches into the item right below it; the checks of today (below item 1)
        // and of item 1 (below item 2) need them not to be stacked like that.
        const auto isDirectlyBelow = [](const ItemBox& upper, const ItemBox& lower)
        {
            return std::abs(lower.x - upper.x) < upper.width && lower.y > upper.y && lower.y - upper.y < 2 * upper.height;
        };
        LOG_OUTPUT(L"Today at (%d, %d); focused items at (%d, %d), (%d, %d), (%d, %d)", boxes[todayIndex].x, boxes[todayIndex].y,
            boxes[0].x, boxes[0].y, boxes[1].x, boxes[1].y, boxes[2].x, boxes[2].y);
        VERIFY_IS_FALSE(isDirectlyBelow(boxes[1], boxes[todayIndex]));
        VERIFY_IS_FALSE(isDirectlyBelow(boxes[2], boxes[1]));
        TestServices::WindowHelper->WaitForIdle();

        // Classifies the pixels of the second pixel row of an item (inside both the 3 pixel item border and the 2 pixel
        // focus border).
        struct EdgeRow
        {
            int focus = 0;
            int focusAlternate = 0;
            int itemBorder = 0;
            int selectedBorder = 0;
            int todayBackground = 0;
            int other = 0;
        };
        const auto classifyTopRow = [&](const CapturedPixels& pixels, const ItemBox& box)
        {
            EdgeRow row;
            for (int x = box.x + 4; x < box.x + box.width - 4; ++x)
            {
                const Color color = pixels.At(x, box.y + 1);
                if (IsNear(color, brushes.FocusBorderBrushColor)) { ++row.focus; }
                else if (IsNear(color, brushes.CalendarItemBackgroundColor)) { ++row.focusAlternate; }
                else if (IsNear(color, brushes.CalendarItemBorderBrushColor)) { ++row.itemBorder; }
                else if (IsNear(color, brushes.SelectedBorderBrushColor)) { ++row.selectedBorder; }
                else if (IsNear(color, brushes.TodayBackgroundColor)) { ++row.todayBackground; }
                else { ++row.other; }
            }
            LOG_OUTPUT(L"Top row: focus %d, focus alternate %d, item border %d, selected border %d, today background %d, other %d",
                row.focus, row.focusAlternate, row.itemBorder, row.selectedBorder, row.todayBackground, row.other);
            return row;
        };
        // Pixels of the given color in the row y of an item, away from the corners of the focus rectangle.
        const auto countInRow = [&](const CapturedPixels& pixels, const ItemBox& box, int y, Color color)
        {
            return CountRowPixels(pixels, box.x + 6, y, box.width - 12, color);
        };
        const auto rowLength = [](const ItemBox& box) { return box.width - 12; };
        const auto verifyNoSystemFocusRect = [&](const CapturedPixels& pixels, const ItemBox& box, const wchar_t* what)
        {
            const int primary = countInRow(pixels, box, box.y - 1, primaryColor);
            const int secondary = countInRow(pixels, box, box.y, secondaryColor);
            LOG_OUTPUT(L"%s: %d primary focus pixels above the item, %d secondary focus pixels in its first row", what, primary, secondary);
            VERIFY_ARE_EQUAL(0, primary);
            VERIFY_ARE_EQUAL(0, secondary);
        };
        const auto focusItem = [&](size_t index)
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(items[index]->Focus(xaml::FocusState::Keyboard));
            });
            VERIFY_IS_TRUE(WaitForUICondition([&]() { return items[index]->FocusState == xaml::FocusState::Keyboard; }));
            TestServices::WindowHelper->WaitForIdle();
        };
        // The framework draws the system focus rectangle after focus moves; capture until its primary ring is there.
        const auto captureWithSystemFocusRect = [&](const ItemBox& box)
        {
            CapturedPixels pixels;
            for (int attempt = 0; attempt < 5; ++attempt)
            {
                pixels = CaptureCalendarView(scene.calendarView);
                if (countInRow(pixels, box, box.y - 1, primaryColor) == rowLength(box))
                {
                    break;
                }
                ::Sleep(100);
            }
            return pixels;
        };

        {
            LOG_OUTPUT(L"Unfocused items draw their item border.");
            auto pixels = CaptureCalendarView(scene.calendarView);
            auto row = classifyTopRow(pixels, boxes[0]);
            VERIFY_IS_TRUE(row.itemBorder > 0);
            VERIFY_ARE_EQUAL(0, row.focus + row.focusAlternate + row.selectedBorder + row.todayBackground + row.other);
            verifyNoSystemFocusRect(pixels, boxes[0], L"unfocused item");
            LOG_OUTPUT(L"The unfocused today item has no border: its first rows are today background.");
            auto todayRow = classifyTopRow(pixels, boxes[todayIndex]);
            VERIFY_ARE_EQUAL(boxes[todayIndex].width - 8, todayRow.todayBackground);
        }

        LOG_OUTPUT(L"DottedLine: the keyboard-focused item draws the dotted focus border instead of its item border, and no system focus rectangle.");
        focusItem(0);
        {
            auto pixels = CaptureCalendarView(scene.calendarView);
            auto focused = classifyTopRow(pixels, boxes[0]);
            LOG_OUTPUT(L"The dotted border alternates the FocusBorderBrush with the CalendarItemBackground.");
            VERIFY_IS_TRUE(focused.focus > 0);
            VERIFY_IS_TRUE(focused.focusAlternate > 0);
            VERIFY_ARE_EQUAL(0, focused.itemBorder + focused.selectedBorder + focused.todayBackground + focused.other);
            verifyNoSystemFocusRect(pixels, boxes[0], L"DottedLine focused item");
            auto unfocused = classifyTopRow(pixels, boxes[1]);
            VERIFY_IS_TRUE(unfocused.itemBorder > 0);
            VERIFY_ARE_EQUAL(0, unfocused.focus + unfocused.focusAlternate + unfocused.other);
        }

        LOG_OUTPUT(L"Moving keyboard focus gives the first item its border back.");
        focusItem(1);
        {
            auto pixels = CaptureCalendarView(scene.calendarView);
            auto previous = classifyTopRow(pixels, boxes[0]);
            VERIFY_IS_TRUE(previous.itemBorder > 0);
            VERIFY_ARE_EQUAL(0, previous.focus + previous.focusAlternate + previous.other);
            auto focused = classifyTopRow(pixels, boxes[1]);
            LOG_OUTPUT(L"The dotted border alternates the FocusBorderBrush with the CalendarItemBackground.");
            VERIFY_IS_TRUE(focused.focus > 0);
            VERIFY_IS_TRUE(focused.focusAlternate > 0);
            VERIFY_ARE_EQUAL(0, focused.itemBorder + focused.selectedBorder + focused.todayBackground + focused.other);
            verifyNoSystemFocusRect(pixels, boxes[1], L"DottedLine focused item");
        }

        LOG_OUTPUT(L"DottedLine on today: today has no focus border brush, so the dotted border is the CalendarItemBackground dashes over the today background.");
        focusItem(todayIndex);
        {
            auto pixels = CaptureCalendarView(scene.calendarView);
            auto focused = classifyTopRow(pixels, boxes[todayIndex]);
            VERIFY_IS_TRUE(focused.focusAlternate > 0);
            VERIFY_IS_TRUE(focused.todayBackground > 0);
            VERIFY_ARE_EQUAL(0, focused.focus + focused.itemBorder + focused.selectedBorder + focused.other);
            verifyNoSystemFocusRect(pixels, boxes[todayIndex], L"DottedLine focused today");
        }

        LOG_OUTPUT(L"HighVisibility: the keyboard-focused item gets the system focus rectangle around its item border.");
        focusVisualKind.Set(xaml::FocusVisualKind::HighVisibility);
        focusItem(1);
        {
            const auto& box = boxes[1];
            auto pixels = captureWithSystemFocusRect(box);
            const int primary = countInRow(pixels, box, box.y - 1, primaryColor);
            const int secondary = countInRow(pixels, box, box.y, secondaryColor);
            LOG_OUTPUT(L"%d of %d primary focus pixels above the item, %d secondary focus pixels in its first row", primary, rowLength(box), secondary);
            VERIFY_ARE_EQUAL(rowLength(box), primary);
            VERIFY_ARE_EQUAL(rowLength(box), secondary);
            auto focused = classifyTopRow(pixels, box);
            VERIFY_IS_TRUE(focused.itemBorder > 0);
            VERIFY_ARE_EQUAL(0, focused.focus + focused.focusAlternate + focused.selectedBorder + focused.other);
            verifyNoSystemFocusRect(pixels, boxes[todayIndex], L"today, no longer focused");
        }

        LOG_OUTPUT(L"HighVisibility: a keyboard-focused selected item keeps drawing its selected border, and the secondary ring uses it too.");
        RunOnUIThread([&]()
        {
            scene.calendarView->SelectedDates->Append(days[2]);
        });
        TestServices::WindowHelper->WaitForIdle();
        focusItem(2);
        {
            const auto& box = boxes[2];
            auto pixels = captureWithSystemFocusRect(box);
            const int primary = countInRow(pixels, box, box.y - 1, primaryColor);
            const int selectedRing = countInRow(pixels, box, box.y, brushes.SelectedBorderBrushColor);
            LOG_OUTPUT(L"%d of %d primary focus pixels above the item, %d SelectedBorderBrush pixels in its first row", primary, rowLength(box), selectedRing);
            VERIFY_ARE_EQUAL(rowLength(box), primary);
            VERIFY_ARE_EQUAL(rowLength(box), selectedRing);
            VERIFY_ARE_EQUAL(0, countInRow(pixels, box, box.y, secondaryColor));
            VERIFY_ARE_EQUAL(0, countInRow(pixels, box, box.y, brushes.CalendarItemBackgroundColor));
            auto focused = classifyTopRow(pixels, box);
            VERIFY_IS_TRUE(focused.selectedBorder > 0);
            VERIFY_ARE_EQUAL(0, focused.focus + focused.itemBorder);
            auto previous = classifyTopRow(pixels, boxes[1]);
            VERIFY_IS_TRUE(previous.itemBorder > 0);
            VERIFY_ARE_EQUAL(0, previous.focus + previous.focusAlternate + previous.other);
            verifyNoSystemFocusRect(pixels, boxes[1], L"previously focused item");
        }
    }

} } } } } }
