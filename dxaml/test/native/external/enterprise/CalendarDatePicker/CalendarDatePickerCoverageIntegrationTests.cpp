// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CalendarDatePickerCoverageIntegrationTests.h"

#include <winstring.h>
#include <XamlTailored.h>
#include <collection.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include "CalendarDatePickerHelper.h"

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::CalendarHelper;
using namespace test_infra;

namespace CalendarDatePickerCoverageMocks
{
    // A picker whose input overrides can mark the event handled before the CalendarDatePicker implementation sees it.
    ref class HandlingCalendarDatePicker sealed : public xaml_controls::CalendarDatePicker
    {
    public:
        property bool HandleInput;

    protected:
        void OnKeyDown(xaml_input::KeyRoutedEventArgs^ e) override
        {
            if (HandleInput)
            {
                e->Handled = true;
            }
            xaml_controls::CalendarDatePicker::OnKeyDown(e);
        }

        void OnPointerPressed(xaml_input::PointerRoutedEventArgs^ e) override
        {
            if (HandleInput)
            {
                e->Handled = true;
            }
            xaml_controls::CalendarDatePicker::OnPointerPressed(e);
        }

        void OnPointerReleased(xaml_input::PointerRoutedEventArgs^ e) override
        {
            if (HandleInput)
            {
                e->Handled = true;
            }
            xaml_controls::CalendarDatePicker::OnPointerReleased(e);
        }
    };
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarDatePicker {

    namespace
    {
        const HRESULT c_uiaElementNotEnabled = static_cast<HRESULT>(0x80040200L);

        HRESULT CaptureHResult(std::function<void()> action)
        {
            try
            {
                action();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }

        Platform::String^ GetCommonState(xaml_controls::CalendarDatePicker^ picker)
        {
            auto templateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(picker, 0));
            VERIFY_IS_NOT_NULL(templateRoot);
            if (templateRoot)
            {
                for (auto group : xaml::VisualStateManager::GetVisualStateGroups(templateRoot))
                {
                    if (group->Name == L"CommonStates")
                    {
                        return group->CurrentState ? group->CurrentState->Name : nullptr;
                    }
                }
            }
            return nullptr;
        }

        xaml_controls::CalendarView^ GetOpenCalendarView(xaml_controls::CalendarDatePicker^ picker)
        {
            return TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::CalendarView>(picker);
        }

        // Loads the picker as the only child of a 400x400 root and returns the root.
        xaml_controls::Grid^ LoadPicker(CalendarDatePickerHelper& helper, std::function<void(xaml_controls::CalendarDatePicker^)> configure)
        {
            xaml_controls::Grid^ rootPanel = nullptr;
            helper.PrepareLoadedEvent();
            auto picker = helper.GetCalendarDatePicker();
            RunOnUIThread([&]()
            {
                picker->Language = L"en-US";
                picker->CalendarIdentifier = wg::CalendarIdentifiers::Gregorian;
                picker->Width = 240;
                if (configure)
                {
                    configure(picker);
                }
            });
            CreateTestResources(rootPanel);
            RunOnUIThread([&]()
            {
                rootPanel->Children->Append(picker);
            });
            helper.WaitForLoaded();
            TestServices::WindowHelper->WaitForIdle();
            return rootPanel;
        }

        void OpenCalendar(CalendarDatePickerHelper& helper)
        {
            helper.PrepareOpenedEvent();
            RunOnUIThread([&]() { helper.GetCalendarDatePicker()->IsCalendarOpen = true; });
            helper.WaitForOpened();
            TestServices::WindowHelper->WaitForIdle();
        }

        void CloseCalendar(CalendarDatePickerHelper& helper)
        {
            helper.PrepareClosedEvent();
            RunOnUIThread([&]() { helper.GetCalendarDatePicker()->IsCalendarOpen = false; });
            helper.WaitForClosed();
            TestServices::WindowHelper->WaitForIdle();
        }

        // The year view fits columns x rows items into its viewport: each item, with its margin, is a column of the
        // viewport wide and a row of the viewport high (same check as CalendarViewIntegrationTests::VerifyItemCountInViewport).
        void VerifyYearViewDimensions(xaml_controls::CalendarView^ calendarView, int columns, int rows)
        {
            auto panel = dynamic_cast<xaml_primitives::CalendarPanel^>(GetTemplateChild(calendarView, L"YearViewPanel"));
            auto scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(GetTemplateChild(calendarView, L"YearViewScrollViewer"));
            VERIFY_IS_TRUE(panel && scrollViewer && panel->Children->Size > 0);
            if (!panel || !scrollViewer || panel->Children->Size == 0)
            {
                return;
            }
            auto item = dynamic_cast<xaml::FrameworkElement^>(panel->Children->GetAt(0));
            VERIFY_IS_NOT_NULL(item);
            if (!item)
            {
                return;
            }
            double width = item->ActualWidth + item->Margin.Left + item->Margin.Right;
            double height = item->ActualHeight + item->Margin.Top + item->Margin.Bottom;
            LOG_OUTPUT(L"Item %.1f x %.1f in a %.1f x %.1f viewport", width, height, scrollViewer->ViewportWidth, scrollViewer->ViewportHeight);
            VERIFY_IS_TRUE(AreClose(scrollViewer->ViewportWidth / columns, width, 1.0));
            VERIFY_IS_TRUE(AreClose(scrollViewer->ViewportHeight / rows, height, 1.0));
        }

        Platform::String^ GetRuntimeClassName(Platform::Object^ object)
        {
            HSTRING className = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetRuntimeClassName(&className));
            auto result = ref new Platform::String(WindowsGetStringRawBuffer(className, nullptr));
            WindowsDeleteString(className);
            return result;
        }
    }

    bool CalendarDatePickerCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CalendarDatePickerCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyDisplayRequestsBeforeAndAfterTemplate()
    {
        TestCleanupWrapper cleanup;
        const auto june15 = MakeEnUsGregorianDate(2020, 6, 15);

        // In both cases the CalendarView has no template yet, as the calendar was never open.
        for (bool setBeforePickerTemplate : { true, false })
        {
            CalendarDatePickerHelper helper;
            auto picker = helper.GetCalendarDatePicker();
            LoadPicker(helper, [june15, setBeforePickerTemplate](xaml_controls::CalendarDatePicker^ datePicker)
            {
                LOG_OUTPUT(L"Request the display date before the template exists.");
                datePicker->SetDisplayDate(june15);
                if (setBeforePickerTemplate)
                {
                    LOG_OUTPUT(L"Request the year view dimensions before the template exists.");
                    datePicker->SetYearDecadeDisplayDimensions(2, 3);
                }
            });
            if (!setBeforePickerTemplate)
            {
                LOG_OUTPUT(L"Request the year view dimensions after the template, before the calendar was open.");
                RunOnUIThread([&]() { picker->SetYearDecadeDisplayDimensions(2, 3); });
            }
            OpenCalendar(helper);

            xaml_controls::CalendarView^ calendarView = nullptr;
            RunOnUIThread([&]()
            {
                calendarView = GetOpenCalendarView(picker);
                VERIFY_IS_NOT_NULL(calendarView);
                if (!calendarView)
                {
                    return;
                }

                LOG_OUTPUT(L"The deferred display date reaches the calendar: 2020-06-15 is inside its month view.");
                auto viewport = dynamic_cast<xaml::FrameworkElement^>(GetTemplateChild(calendarView, L"MonthViewScrollViewer"));
                VERIFY_IS_NOT_NULL(viewport);
                auto dayItems = ref new Platform::Collections::Vector<xaml_controls::CalendarViewDayItem^>();
                TreeHelper::GetVisualChildrenByType(calendarView, dayItems);
                bool found = false;
                for (auto dayItem : dayItems)
                {
                    if (viewport && IsSameEnUsGregorianDay(dayItem->Date, june15))
                    {
                        auto offset = dayItem->TransformToVisual(viewport)->TransformPoint(wf::Point(0, 0));
                        found = offset.Y >= -0.5 && offset.Y + dayItem->ActualHeight <= viewport->ActualHeight + 0.5;
                    }
                }
                VERIFY_IS_TRUE(found);
                calendarView->DisplayMode = xaml_controls::CalendarViewDisplayMode::Year;
            });
            TestServices::WindowHelper->WaitForIdle();

            RunOnUIThread([&]()
            {
                if (calendarView)
                {
                    VERIFY_ARE_EQUAL(FormatEnUsGregorian(L"year", june15), calendarView->TemplateSettings->HeaderText);
                    VerifyYearViewDimensions(calendarView, 2, 3);
                }
            });
            CloseCalendar(helper);
        }

        LOG_OUTPUT(L"With the template applied, the dimensions reach the calendar directly.");
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        LoadPicker(helper, nullptr);
        OpenCalendar(helper);

        xaml_controls::CalendarView^ calendarView = nullptr;
        RunOnUIThread([&]()
        {
            calendarView = GetOpenCalendarView(picker);
            VERIFY_IS_NOT_NULL(calendarView);
            if (calendarView)
            {
                calendarView->DisplayMode = xaml_controls::CalendarViewDisplayMode::Year;
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { picker->SetYearDecadeDisplayDimensions(2, 3); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            if (calendarView)
            {
                VerifyYearViewDimensions(calendarView, 2, 3);
            }
            picker->SetYearDecadeDisplayDimensions(3, 2);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            if (calendarView)
            {
                VerifyYearViewDimensions(calendarView, 3, 2);
            }
        });

        CloseCalendar(helper);
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyLightDismissOverlayModeForwardedAfterTemplate()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        LoadPicker(helper, nullptr);

        RunOnUIThread([&]()
        {
            auto root = dynamic_cast<xaml::FrameworkElement^>(helper.GetTemplateChild(L"Root"));
            VERIFY_IS_NOT_NULL(root);
            auto flyout = root ? xaml_primitives::FlyoutBase::GetAttachedFlyout(root) : nullptr;
            VERIFY_IS_NOT_NULL(flyout);
            if (!flyout)
            {
                return;
            }

            for (auto mode : { xaml_controls::LightDismissOverlayMode::On, xaml_controls::LightDismissOverlayMode::Off, xaml_controls::LightDismissOverlayMode::Auto })
            {
                picker->LightDismissOverlayMode = mode;
                VERIFY_ARE_EQUAL(mode, picker->LightDismissOverlayMode);
                VERIFY_ARE_EQUAL(mode, flyout->LightDismissOverlayMode);
            }
        });
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyDeselectingCalendarDateClearsDate()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        const auto date = MakeEnUsGregorianDate(2020, 6, 15);

        struct Change
        {
            bool hadOld;
            bool hasNew;
            wf::DateTime newDate;
            Platform::Object^ newBox;
        };
        auto changes = std::make_shared<std::vector<Change>>();
        auto dateChangedRegistration = CreateSafeEventRegistration(xaml_controls::CalendarDatePicker, DateChanged);

        LoadPicker(helper, [date](xaml_controls::CalendarDatePicker^ datePicker)
        {
            datePicker->SetDisplayDate(date);
            datePicker->PlaceholderText = L"Pick a date";
        });

        RunOnUIThread([&]()
        {
            dateChangedRegistration.Attach(picker, ref new wf::TypedEventHandler<xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateChangedEventArgs^>(
                [changes](xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateChangedEventArgs^ args)
            {
                Change change = {};
                change.hadOld = args->OldDate != nullptr;
                change.hasNew = args->NewDate != nullptr;
                if (args->NewDate)
                {
                    change.newDate = args->NewDate->Value;
                    change.newBox = args->NewDate;
                }
                changes->push_back(change);
            }));
        });

        OpenCalendar(helper);
        helper.PrepareClosedEvent();
        RunOnUIThread([&]()
        {
            auto calendarView = GetOpenCalendarView(picker);
            VERIFY_IS_NOT_NULL(calendarView);
            if (calendarView)
            {
                LOG_OUTPUT(L"Selecting a date in the calendar sets Date and closes the calendar.");
                calendarView->SelectedDates->Append(date);
            }
        });
        helper.WaitForClosed();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(picker->Date);
            VERIFY_IS_TRUE(picker->Date && IsSameEnUsGregorianDay(date, picker->Date->Value));
            VERIFY_IS_FALSE(picker->IsCalendarOpen);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
            if (changes->size() == 1)
            {
                VERIFY_IS_FALSE((*changes)[0].hadOld);
                VERIFY_IS_TRUE((*changes)[0].hasNew);
                VERIFY_IS_TRUE(IsSameEnUsGregorianDay(date, (*changes)[0].newDate));
                // A boxed DateTime reports the WinRT parameterized reference type name.
                VERIFY_ARE_EQUAL(ref new Platform::String(L"Windows.Foundation.IReference`1<Windows.Foundation.DateTime>"), GetRuntimeClassName((*changes)[0].newBox));
            }
            auto dateText = dynamic_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);
            if (dateText)
            {
                VERIFY_ARE_NOT_EQUAL(ref new Platform::String(L"Pick a date"), dateText->Text);
            }
            changes->clear();
        });

        OpenCalendar(helper);
        RunOnUIThread([&]()
        {
            auto calendarView = GetOpenCalendarView(picker);
            VERIFY_IS_NOT_NULL(calendarView);
            if (calendarView)
            {
                VERIFY_ARE_EQUAL(1u, calendarView->SelectedDates->Size);
                LOG_OUTPUT(L"Clearing the calendar selection clears Date.");
                calendarView->SelectedDates->Clear();
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(picker->Date);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(changes->size()));
            if (changes->size() == 1)
            {
                VERIFY_IS_TRUE((*changes)[0].hadOld);
                VERIFY_IS_FALSE((*changes)[0].hasNew);
            }
            auto dateText = dynamic_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);
            if (dateText)
            {
                VERIFY_ARE_EQUAL(ref new Platform::String(L"Pick a date"), dateText->Text);
            }
        });

        CloseCalendar(helper);
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyPointerOverStateBetweenHeaderBodyAndFlyout()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        xaml_controls::Border^ outside = nullptr;
        xaml_controls::Border^ header = nullptr;
        PointerMoveWaiter pointerMoves;

        auto rootPanel = LoadPicker(helper, [&header](xaml_controls::CalendarDatePicker^ datePicker)
        {
            // A hit-testable Header, so the pointer is over the Header itself rather than over empty space next to text.
            header = ref new xaml_controls::Border();
            header->Height = 30;
            header->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Orange);
            datePicker->Header = header;
            datePicker->VerticalAlignment = xaml::VerticalAlignment::Top;
            datePicker->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        });

        xaml::FrameworkElement^ body = nullptr;
        RunOnUIThread([&]()
        {
            outside = ref new xaml_controls::Border();
            outside->Width = 60;
            outside->Height = 60;
            outside->HorizontalAlignment = xaml::HorizontalAlignment::Right;
            outside->VerticalAlignment = xaml::VerticalAlignment::Bottom;
            outside->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Gray);
            rootPanel->Children->Append(outside);
            pointerMoves.Attach(rootPanel);
            body = dynamic_cast<xaml::FrameworkElement^>(helper.GetTemplateChild(L"Background"));
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(header);
        VERIFY_IS_NOT_NULL(body);
        if (!header || !body)
        {
            return;
        }

        auto moveAndVerify = [&](xaml::FrameworkElement^ target, const wchar_t* expectedState)
        {
            pointerMoves.MoveMouseAndWait(target);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(ref new Platform::String(expectedState), GetCommonState(picker));
            });
        };

        moveAndVerify(outside, L"Normal");
        LOG_OUTPUT(L"Entering the picker over its Header doesn't count as pointer over the picker.");
        moveAndVerify(header, L"Normal");
        LOG_OUTPUT(L"Moving from the Header onto the body, without leaving the picker, enters the pointer-over state.");
        moveAndVerify(body, L"PointerOver");
        LOG_OUTPUT(L"Moving from the body onto the Header leaves the pointer-over state.");
        moveAndVerify(header, L"Normal");
        moveAndVerify(body, L"PointerOver");

        OpenCalendar(helper);
        xaml::FrameworkElement^ calendarView = nullptr;
        RunOnUIThread([&]()
        {
            calendarView = GetOpenCalendarView(picker);
            if (calendarView)
            {
                // The flyout CalendarView lives in a Popup outside rootPanel's visual tree.
                pointerMoves.Attach(calendarView);
            }
        });
        VERIFY_IS_NOT_NULL(calendarView);
        if (calendarView)
        {
            LOG_OUTPUT(L"The pointer over the open calendar isn't over the picker body.");
            pointerMoves.MoveMouseAndWait(calendarView);
            RunOnUIThread([&]()
            {
                VERIFY_ARE_NOT_EQUAL(ref new Platform::String(L"PointerOver"), GetCommonState(picker));
            });
        }
        CloseCalendar(helper);
        moveAndVerify(outside, L"Normal");
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyNestedPickerInHeaderDoesNotLeakTargetClassification()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper outerHelper;
        auto outerPicker = outerHelper.GetCalendarDatePicker();
        xaml_controls::CalendarDatePicker^ innerPicker = nullptr;
        xaml_controls::Border^ outside = nullptr;
        PointerMoveWaiter pointerMoves;

        auto rootPanel = LoadPicker(outerHelper, [&innerPicker](xaml_controls::CalendarDatePicker^ datePicker)
        {
            innerPicker = ref new xaml_controls::CalendarDatePicker();
            innerPicker->Language = L"en-US";
            innerPicker->CalendarIdentifier = wg::CalendarIdentifiers::Gregorian;
            innerPicker->Width = 200;
            datePicker->Header = innerPicker;
            datePicker->VerticalAlignment = xaml::VerticalAlignment::Top;
            datePicker->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        });

        xaml::FrameworkElement^ outerBody = nullptr;
        xaml::FrameworkElement^ innerBody = nullptr;
        RunOnUIThread([&]()
        {
            outside = ref new xaml_controls::Border();
            outside->Width = 60;
            outside->Height = 60;
            outside->HorizontalAlignment = xaml::HorizontalAlignment::Right;
            outside->VerticalAlignment = xaml::VerticalAlignment::Bottom;
            outside->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Gray);
            rootPanel->Children->Append(outside);
            pointerMoves.Attach(rootPanel);
            auto outerTemplateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(outerPicker, 0));
            outerBody = outerTemplateRoot ? dynamic_cast<xaml::FrameworkElement^>(outerTemplateRoot->FindName(L"Background")) : nullptr;
            auto innerTemplateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(innerPicker, 0));
            innerBody = innerTemplateRoot ? dynamic_cast<xaml::FrameworkElement^>(innerTemplateRoot->FindName(L"Background")) : nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(innerPicker);
        VERIFY_IS_NOT_NULL(outerBody);
        VERIFY_IS_NOT_NULL(innerBody);
        VERIFY_IS_FALSE(outerBody == innerBody);
        if (!innerPicker || !outerBody || !innerBody)
        {
            return;
        }

        // Hovering innerBody raises PointerMoved on innerPicker first (IsChildOfTarget == true) and then bubbles
        // the same OriginalSource to outerPicker, where it lives under outerPicker's Header (IsChildOfTarget == false).
        // A shared static cache would leak innerPicker's true result into outerPicker.
        pointerMoves.MoveMouseAndWait(outside);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Normal"), GetCommonState(innerPicker));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Normal"), GetCommonState(outerPicker));
        });

        pointerMoves.MoveMouseAndWait(innerBody);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"PointerOver"), GetCommonState(innerPicker));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Normal"), GetCommonState(outerPicker));
        });

        pointerMoves.MoveMouseAndWait(outerBody);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Normal"), GetCommonState(innerPicker));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"PointerOver"), GetCommonState(outerPicker));
        });

        pointerMoves.MoveMouseAndWait(outside);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Normal"), GetCommonState(innerPicker));
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Normal"), GetCommonState(outerPicker));
        });
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyPointerCaptureLostCancelsPendingOpen()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        auto captureLostCount = std::make_shared<int>(0);
        auto openedCount = std::make_shared<int>(0);
        auto pointerPressed = std::make_shared<Event>();
        auto pointerReleased = std::make_shared<Event>();
        PointerMoveWaiter pointerMoves;
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::CalendarDatePicker, Opened);

        auto rootPanel = LoadPicker(helper, nullptr);

        xaml::FrameworkElement^ body = nullptr;
        RunOnUIThread([&]()
        {
            pointerMoves.Attach(rootPanel);
            body = dynamic_cast<xaml::FrameworkElement^>(helper.GetTemplateChild(L"Background"));
            picker->AddHandler(xaml::UIElement::PointerPressedEvent, ref new xaml_input::PointerEventHandler(
                [pointerPressed](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
            {
                safe_cast<xaml::UIElement^>(sender)->CapturePointer(args->Pointer);
                pointerPressed->Set();
            }), true);
            picker->AddHandler(xaml::UIElement::PointerReleasedEvent, ref new xaml_input::PointerEventHandler(
                [pointerReleased](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                pointerReleased->Set();
            }), true);
            picker->AddHandler(xaml::UIElement::PointerCaptureLostEvent, ref new xaml_input::PointerEventHandler(
                [captureLostCount](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                ++(*captureLostCount);
            }), true);
            openedRegistration.Attach(picker, ref new wf::EventHandler<Platform::Object^>(
                [openedCount](Platform::Object^, Platform::Object^)
            {
                ++(*openedCount);
            }));
        });
        VERIFY_IS_NOT_NULL(body);
        if (!body)
        {
            return;
        }

        bool buttonDown = true;
        auto releaseButton = wil::scope_exit([&]()
        {
            if (buttonDown)
            {
                try { TestServices::InputHelper->MouseButtonUp(body, 0, 0, MouseButton::Left); } catch (...) {}
            }
        });

        pointerMoves.MoveMouseAndWait(body);
        pointerPressed->Reset();
        TestServices::InputHelper->MouseButtonDown(body, 0, 0, MouseButton::Left);
        pointerPressed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Pressed"), GetCommonState(picker));
            VERIFY_ARE_EQUAL(1u, picker->PointerCaptures ? picker->PointerCaptures->Size : 0u);
            LOG_OUTPUT(L"Release the capture while the button is still down.");
            picker->ReleasePointerCaptures();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *captureLostCount);
            VERIFY_ARE_EQUAL(ref new Platform::String(L"PointerOver"), GetCommonState(picker));
        });

        pointerReleased->Reset();
        TestServices::InputHelper->MouseButtonUp(body, 0, 0, MouseButton::Left);
        buttonDown = false;
        pointerReleased->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The cancelled press doesn't open the calendar.");
            VERIFY_IS_FALSE(picker->IsCalendarOpen);
            VERIFY_ARE_EQUAL(0, *openedCount);
        });

        LOG_OUTPUT(L"A complete click still opens it.");
        helper.PrepareOpenedEvent();
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, body);
        helper.WaitForOpened();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(picker->IsCalendarOpen);
            VERIFY_ARE_EQUAL(1, *openedCount);
        });
        CloseCalendar(helper);
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyHandledInputFromDerivedPickerIsIgnored()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerCoverageMocks::HandlingCalendarDatePicker^ picker = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto openedEvent = std::make_shared<Event>();
        auto enterKeyUp = std::make_shared<Event>();
        auto pointerReleased = std::make_shared<Event>();
        auto openedCount = std::make_shared<int>(0);
        auto loadedRegistration = CreateSafeEventRegistration(xaml_controls::CalendarDatePicker, Loaded);
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::CalendarDatePicker, Opened);

        CreateTestResources(rootPanel);
        RunOnUIThread([&]()
        {
            picker = ref new CalendarDatePickerCoverageMocks::HandlingCalendarDatePicker();
            picker->Width = 240;
            picker->HandleInput = true;
            loadedRegistration.Attach(picker, [loadedEvent]() { loadedEvent->Set(); });
            openedRegistration.Attach(picker, ref new wf::EventHandler<Platform::Object^>(
                [openedEvent, openedCount](Platform::Object^, Platform::Object^)
            {
                ++(*openedCount);
                openedEvent->Set();
            }));
            picker->AddHandler(xaml::UIElement::KeyUpEvent, ref new xaml_input::KeyEventHandler(
                [enterKeyUp](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
            {
                if (args->Key == ::Windows::System::VirtualKey::Enter)
                {
                    enterKeyUp->Set();
                }
            }), true);
            picker->AddHandler(xaml::UIElement::PointerReleasedEvent, ref new xaml_input::PointerEventHandler(
                [pointerReleased](Platform::Object^, xaml_input::PointerRoutedEventArgs^)
            {
                pointerReleased->Set();
            }), true);
            rootPanel->Children->Append(picker);
        });
        loadedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        xaml::FrameworkElement^ body = nullptr;
        RunOnUIThread([&]() { body = dynamic_cast<xaml::FrameworkElement^>(GetTemplateChild(picker, L"Background")); });
        VERIFY_IS_NOT_NULL(body);
        if (!body)
        {
            return;
        }

        xaml_controls::CalendarDatePicker^ pickerAsBase = picker;
        FocusTestHelper::EnsureFocus(pickerAsBase, xaml::FocusState::Keyboard);
        LOG_OUTPUT(L"Enter that the derived picker already handled doesn't open the calendar.");
        enterKeyUp->Reset();
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        enterKeyUp->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_FALSE(picker->IsCalendarOpen); });

        LOG_OUTPUT(L"A click whose press and release were already handled doesn't open it either.");
        pointerReleased->Reset();
        TestServices::InputHelper->ClickMouseButton(MouseButton::Left, body);
        pointerReleased->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(picker->IsCalendarOpen);
            VERIFY_ARE_EQUAL(0, *openedCount);
            VERIFY_ARE_NOT_EQUAL(ref new Platform::String(L"Pressed"), GetCommonState(picker));
            picker->HandleInput = false;
        });

        LOG_OUTPUT(L"Once the derived picker stops handling input, Enter opens the calendar.");
        FocusTestHelper::EnsureFocus(pickerAsBase, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter");
        openedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(picker->IsCalendarOpen);
            VERIFY_ARE_EQUAL(1, *openedCount);
            picker->IsCalendarOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyAutomationPeerInvokeValueAndPatterns()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        LoadPicker(helper, nullptr);

        xaml_automation_peers::AutomationPeer^ peer = nullptr;
        RunOnUIThread([&]()
        {
            peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(picker);
            VERIFY_IS_NOT_NULL(peer);
            if (!peer)
            {
                return;
            }

            LOG_OUTPUT(L"The peer itself provides Invoke and Value; other patterns come from the base peer.");
            VERIFY_IS_TRUE(AreSameObject(peer, peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke)));
            VERIFY_IS_TRUE(AreSameObject(peer, peer->GetPattern(xaml_automation_peers::PatternInterface::Value)));
            VERIFY_IS_TRUE(peer->GetPattern(xaml_automation_peers::PatternInterface::Toggle) == nullptr);
            VERIFY_IS_TRUE(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse) == nullptr);

            LOG_OUTPUT(L"The Value pattern is read-only.");
            auto valueProvider = safe_cast<xaml_automation::Provider::IValueProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Value));
            VERIFY_IS_TRUE(valueProvider->IsReadOnly);
            VERIFY_ARE_EQUAL(E_NOTIMPL, CaptureHResult([&]() { valueProvider->SetValue(L"6/15/2020"); }));
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { valueProvider->SetValue(nullptr); }));
            VERIFY_IS_NULL(picker->Date);
            VERIFY_IS_FALSE(picker->IsCalendarOpen);
        });
        if (!peer)
        {
            return;
        }

        LOG_OUTPUT(L"Invoke opens the calendar.");
        helper.PrepareOpenedEvent();
        RunOnUIThread([&]()
        {
            safe_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke))->Invoke();
        });
        helper.WaitForOpened();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_TRUE(picker->IsCalendarOpen); });
        CloseCalendar(helper);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Invoke on a disabled picker fails with UIA_E_ELEMENTNOTENABLED.");
            picker->IsEnabled = false;
            auto invokeProvider = safe_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            VERIFY_ARE_EQUAL(c_uiaElementNotEnabled, CaptureHResult([&]() { invokeProvider->Invoke(); }));
            VERIFY_IS_FALSE(picker->IsCalendarOpen);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { VERIFY_IS_FALSE(picker->IsCalendarOpen); });
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyRetemplateStopsListeningToOldCalendarView()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        const auto oldDate = MakeEnUsGregorianDate(2020, 6, 15);
        const auto newDate = MakeEnUsGregorianDate(2020, 7, 20);

        auto dateChangedCount = std::make_shared<int>(0);
        auto dateChangedRegistration = CreateSafeEventRegistration(xaml_controls::CalendarDatePicker, DateChanged);
        LoadPicker(helper, nullptr);

        xaml_controls::CalendarView^ oldCalendarView = nullptr;
        xaml_controls::CalendarView^ newCalendarView = nullptr;
        RunOnUIThread([&]()
        {
            dateChangedRegistration.Attach(picker, ref new wf::TypedEventHandler<xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateChangedEventArgs^>(
                [dateChangedCount](xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateChangedEventArgs^)
            {
                ++*dateChangedCount;
            }));

            // The CalendarView lives in the flyout attached to the template's Root element.
            auto oldRoot = dynamic_cast<xaml::FrameworkElement^>(helper.GetTemplateChild(L"Root"));
            VERIFY_IS_NOT_NULL(oldRoot);
            auto oldFlyout = dynamic_cast<xaml_controls::Flyout^>(xaml_primitives::FlyoutBase::GetAttachedFlyout(oldRoot));
            VERIFY_IS_NOT_NULL(oldFlyout);
            oldCalendarView = dynamic_cast<xaml_controls::CalendarView^>(oldFlyout->Content);
            VERIFY_IS_NOT_NULL(oldCalendarView);
            VERIFY_IS_NULL(picker->Date);

            LOG_OUTPUT(L"Apply a second template whose Root, CalendarView and DateText are new elements.");
            picker->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(LR"(
                <ControlTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" TargetType="CalendarDatePicker">
                    <Grid x:Name="Root">
                        <FlyoutBase.AttachedFlyout>
                            <Flyout>
                                <CalendarView x:Name="CalendarView" />
                            </Flyout>
                        </FlyoutBase.AttachedFlyout>
                        <TextBlock x:Name="DateText" />
                    </Grid>
                </ControlTemplate>)"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto root = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(picker, 0));
            VERIFY_IS_NOT_NULL(root);
            auto flyout = dynamic_cast<xaml_controls::Flyout^>(xaml_primitives::FlyoutBase::GetAttachedFlyout(root));
            VERIFY_IS_NOT_NULL(flyout);
            newCalendarView = dynamic_cast<xaml_controls::CalendarView^>(flyout->Content);
            VERIFY_IS_NOT_NULL(newCalendarView);
            VERIFY_IS_FALSE(AreSameObject(oldCalendarView, newCalendarView));

            LOG_OUTPUT(L"Selecting a date in the replaced template's CalendarView does not change Date.");
            VERIFY_ARE_EQUAL(static_cast<int>(xaml_controls::CalendarViewSelectionMode::Single), static_cast<int>(oldCalendarView->SelectionMode));
            oldCalendarView->SelectedDates->Append(oldDate);
            VERIFY_ARE_EQUAL(1u, oldCalendarView->SelectedDates->Size);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(picker->Date);
            VERIFY_ARE_EQUAL(0, *dateChangedCount);

            LOG_OUTPUT(L"Selecting a date in the new template's CalendarView sets Date and raises DateChanged once.");
            newCalendarView->SelectedDates->Append(newDate);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(picker->Date);
            VERIFY_IS_TRUE(picker->Date && IsSameEnUsGregorianDay(newDate, picker->Date->Value));
            VERIFY_ARE_EQUAL(1, *dateChangedCount);
            dateChangedRegistration.Detach();
            oldCalendarView = nullptr;
            newCalendarView = nullptr;
        });
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyCalendarOpensAfterCalendarViewStyleChange()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        LoadPicker(helper, nullptr);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Give the loaded picker a CalendarViewStyle that doesn't set the font sizes, unlike the default one.");
            picker->CalendarViewStyle = ref new xaml::Style(xaml_controls::CalendarView::typeid);
        });

        OpenCalendar(helper);

        RunOnUIThread([&]()
        {
            auto calendarView = GetOpenCalendarView(picker);
            VERIFY_IS_NOT_NULL(calendarView);
            if (calendarView)
            {
                VERIFY_ARE_EQUAL(20.0, calendarView->DayItemFontSize);
            }
        });

        CloseCalendar(helper);
    }

    void CalendarDatePickerCoverageIntegrationTests::VerifyPlaceholderTextUpdatesAtRuntime()
    {
        TestCleanupWrapper cleanup;
        CalendarDatePickerHelper helper;
        auto picker = helper.GetCalendarDatePicker();
        LoadPicker(helper, nullptr);

        RunOnUIThread([&]()
        {
            auto dateText = dynamic_cast<xaml_controls::TextBlock^>(GetTemplateChild(picker, L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);
            if (!dateText)
            {
                return;
            }

            // Updating PlaceholderText at runtime while Date is null must update the displayed DateText.
            picker->PlaceholderText = L"Pick a due date";
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Pick a due date"), dateText->Text);

            picker->PlaceholderText = L"Select date";
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Select date"), dateText->Text);

            // When Date is set, changing PlaceholderText must keep showing the formatted date, then use the new placeholder once cleared.
            picker->Language = L"en-US";
            picker->CalendarIdentifier = L"GregorianCalendar";
            picker->DateFormat = L"{year.full}-{month.integer(2)}-{day.integer(2)}";
            picker->Date = ref new Platform::Box<wf::DateTime>(MakeEnUsGregorianDate(2026, 6, 15));
            VERIFY_ARE_EQUAL(Platform::StringReference(L"2026-06-15"), dateText->Text);

            picker->PlaceholderText = L"Updated after clear";
            VERIFY_ARE_EQUAL(Platform::StringReference(L"2026-06-15"), dateText->Text);

            picker->Date = nullptr;
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Updated after clear"), dateText->Text);
        });
    }

} } } } } }
