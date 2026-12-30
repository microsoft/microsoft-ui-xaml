// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CalendarDatePickerIntegrationTests.h"

#include <XamlTailored.h>
#include <Utils.h>
#include <TestEvent.h>
#include <collection.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <FlyoutHelper.h>
#include <SafeEventRegistration.h>
#include <RuntimeEnabledFeaturesEnum.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <CalendarDatePickerFallbackFormat.h>
#include "CalendarDatePickerHelper.h"
#include <WUCRenderingScopeGuard.h>
#include "FeatureFlags.h"

using namespace std;
using namespace std::placeholders;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common::CalendarHelper;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarDatePicker {


    bool CalendarDatePickerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }


    bool CalendarDatePickerIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //

    void CalendarDatePickerIntegrationTests::ValidateDefaultPropertyValues()
    {
        RunOnUIThread([&]()
        {
            auto cp = ref new Microsoft::UI::Xaml::Controls::CalendarDatePicker();
            VERIFY_ARE_EQUAL(cp->FirstDayOfWeek, ::Windows::Globalization::DayOfWeek::Sunday);
            VERIFY_ARE_EQUAL(cp->DisplayMode, Microsoft::UI::Xaml::Controls::CalendarViewDisplayMode::Month);
            VERIFY_ARE_EQUAL(cp->IsTodayHighlighted, true);
            VERIFY_ARE_EQUAL(cp->IsOutOfScopeEnabled, true);
            VERIFY_ARE_EQUAL(cp->IsGroupLabelVisible, false);

            ::Windows::Globalization::Calendar^ calendar = ref new ::Windows::Globalization::Calendar();
            calendar->SetToNow();

            calendar->AddYears(-100);

            calendar->Month = calendar->FirstMonthInThisYear;
            calendar->Day = calendar->FirstDayInThisMonth;

            auto minDate = calendar->GetDateTime();

            calendar->AddYears(200);

            calendar->Month = calendar->LastMonthInThisYear;
            calendar->Day = calendar->LastDayInThisMonth;

            auto maxDate = calendar->GetDateTime();

            CompareDate comparer;
            VERIFY_IS_TRUE(comparer(cp->MinDate, minDate));
            VERIFY_IS_TRUE(comparer(cp->MaxDate, maxDate));
        });
    }

    void CalendarDatePickerIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        // Note: CalendarDatePicker can't use below commented line to test "CanEnterAndLeaveLiveTree"
        // the problem is in below helper, we did these:
        //  1. create CalendarDatePicker
        //  2. added into visual tree
        //  3. test loaded and unloaded event
        //  4. remove CalendarDatePicker from visual tree
        //  5. destroy CalendarDatePicker
        //  .....

        // because we destroy CalendarDatePicker after we remove it from visual tree, so if there are any left work in build tree services, they can't be cleaned up correctly.
        // this should happens on ListView and GridView, however for default ListView and GridView (especially in below helper method) are empty and there is no buildtree work.
        // But for default CalendarDatePicker, we have! because default CalendarDatePicker will show the dates in 3 years.

        //Generic::FrameworkElementTests<Microsoft::UI::Xaml::Controls::CalendarDatePicker>::CanEnterAndLeaveLiveTree();

        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;

        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();

        // remove from visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Clear();
        });

        TestServices::WindowHelper->WaitForIdle();
    }

    void CalendarDatePickerIntegrationTests::CanOpenFlyoutByTapping()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::TextBlock^ dateText = nullptr;
        xaml_controls::Primitives::FlyoutBase^ flyout = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::Grid^>(helper.GetTemplateChild(L"Root"));
            dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));

            VERIFY_IS_NOT_NULL(root);
            VERIFY_IS_NOT_NULL(dateText);

            flyout = xaml_controls::Primitives::FlyoutBase::GetAttachedFlyout(root);
            VERIFY_IS_NOT_NULL(flyout);
        });

        helper.PrepareOpenedEvent();

        TestServices::InputHelper->Tap(dateText);

        helper.WaitForOpened();

        TestServices::WindowHelper->WaitForIdle();

        helper.PrepareClosedEvent();

        RunOnUIThread([&]()
        {
            // close the flyout before exiting.
            flyout->Hide();
        });
        helper.WaitForClosed();

        TestServices::WindowHelper->WaitForIdle();
    }


    void CalendarDatePickerIntegrationTests::CanOpenFlyoutByKeyboard()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;

        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            cp->Focus(Microsoft::UI::Xaml::FocusState::Programmatic);
        });

        helper.PrepareOpenedEvent();
        TestServices::WindowHelper->WaitForIdle();

        // press enter to open flyout
        TestServices::KeyboardHelper->Enter();

        helper.WaitForOpened();

        // escape to close the flyout
        TestServices::KeyboardHelper->Escape();

        TestServices::WindowHelper->WaitForIdle();
        helper.PrepareOpenedEvent();

        RunOnUIThread([&]()
        {
            cp->Focus(Microsoft::UI::Xaml::FocusState::Programmatic);
        });
        TestServices::WindowHelper->WaitForIdle();

        // press space to open flyout
        TestServices::KeyboardHelper->PressKeySequence("$d$_ #$u$_ ");

        helper.WaitForOpened();

        // escape to close the flyout
        TestServices::KeyboardHelper->Escape();
        TestServices::WindowHelper->WaitForIdle();
    }


    void CalendarDatePickerIntegrationTests::CanOpenCloseFlyoutBySettingIsCalendarOpen()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        helper.PrepareOpenedEvent();

        RunOnUIThread([&]()
        {
            cp->IsCalendarOpen = true;
        });
        helper.WaitForOpened();

        helper.PrepareClosedEvent();

        RunOnUIThread([&]()
        {
            cp->IsCalendarOpen = false;
        });

        helper.WaitForClosed();

        RunOnUIThread([&]()
        {
            // disable CP to make sure input pane is not open during clean up.
            cp->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void CalendarDatePickerIntegrationTests::CanCloseFlyoutBySelectingADate()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        xaml_controls::TextBlock^ dateText = nullptr;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Primitives::FlyoutBase^ flyout = nullptr;
        xaml_controls::CalendarView^ calendarView = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            cp->IsOutOfScopeEnabled = false;
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);

            root = safe_cast<xaml_controls::Grid^>(helper.GetTemplateChild(L"Root"));
            VERIFY_IS_NOT_NULL(root);

            flyout = xaml_controls::Primitives::FlyoutBase::GetAttachedFlyout(root);
            VERIFY_IS_NOT_NULL(flyout);

            auto content = safe_cast<xaml_controls::Flyout^>(flyout)->Content;
            calendarView = safe_cast<xaml_controls::CalendarView^>(content);
            VERIFY_IS_NOT_NULL(calendarView);


            calendarView->MinDate = ConvertToDateTime(1, 2000, 1, 1);
            calendarView->MaxDate = ConvertToDateTime(1, 2001, 1, 1);
            calendarView->UpdateLayout();
        });


        TestServices::InputHelper->Tap(dateText);

        TestServices::WindowHelper->WaitForIdle();

        helper.PrepareClosedEvent();

        RunOnUIThread([&]()
        {
            calendarView->SelectedDates->Append(ConvertToDateTime(1, 2000, 10, 21));
        });

        helper.WaitForClosed();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"actual text: %s.", dateText->Text->Data());
            
            // U+200E is the left-to-right mark Unicode character.
            VERIFY_IS_TRUE(dateText->Text == L"\u200E10\u200E/\u200E21\u200E/\u200E2000");
        });

        RunOnUIThread([&]()
        {
            // disable CP to make sure input pane is not open during clean up.
            cp->IsEnabled = false;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void CalendarDatePickerIntegrationTests::ValidateDateIsCoerced()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
            cp->MinDate = ConvertToDateTime(1, 2000, 1, 1);
            cp->MaxDate = ConvertToDateTime(1, 2002, 1, 1);
            cp->Date = ConvertToDateTime(1, 2001, 1, 1);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(cp->Date);
            VERIFY_ARE_EQUAL(cp->Date->Value.UniversalTime, ConvertToDateTime(1, 2001, 1, 1).UniversalTime);

            // make date beyond the range.
            // it should be coerced to min/max
            cp->Date = ConvertToDateTime(1, 2010, 1, 1);
            cp->UpdateLayout();
            VERIFY_IS_NOT_NULL(cp->Date);
            VERIFY_ARE_EQUAL(cp->Date->Value.UniversalTime, cp->MaxDate.UniversalTime);

            cp->Date = ConvertToDateTime(1, 1999, 1, 1);
            cp->UpdateLayout();
            VERIFY_IS_NOT_NULL(cp->Date);
            VERIFY_ARE_EQUAL(cp->Date->Value.UniversalTime, cp->MinDate.UniversalTime);
        });
    }

    void CalendarDatePickerIntegrationTests::CanFormatDate()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        xaml_controls::TextBlock^ dateText = nullptr;

        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
            cp->MinDate = ConvertToDateTime(1, 2000, 1, 1);
            cp->MaxDate = ConvertToDateTime(1, 2002, 1, 1);
            cp->Date = ConvertToDateTime(1, 2001, 1, 1);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            cp->DateFormat = "{dayofweek.full}, {month.full} {day.integer}, {year.full}";   // equivalent to "longdate"
            cp->UpdateLayout();

            LOG_OUTPUT(L"actual text: %s.", dateText->Text->Data());
            VERIFY_IS_TRUE(dateText->Text == L"Monday, January 1, 2001");
        });
    }

    void CalendarDatePickerIntegrationTests::CanFormatDateWhenUserShortDatePatternIsInvalid()
    {
        TestCleanupWrapper cleanup;

        // An invalid user short date format makes DateTimeFormatter.ShortDate fail. Simulate that
        // without touching the machine's regional settings. Start with the simulation off so the
        // test can show the displayed text switches from the short date to the fallback.
        RuntimeEnabledFeatureOverride simulateShortDateFailure(
            RuntimeFeatureBehavior::RuntimeEnabledFeature::SimulateShortDateFormatterFailureForTest, false);

        auto shortDateFormatter = ::Windows::Globalization::DateTimeFormatting::DateTimeFormatter::ShortDate;
        auto fallbackFormatter = ref new ::Windows::Globalization::DateTimeFormatting::DateTimeFormatter(Platform::StringReference(CalendarDatePickerFallbackDateFormat));
        const auto firstDate = ConvertToDateTime(1, 2001, 1, 1);
        const auto secondDate = ConvertToDateTime(1, 2001, 2, 3);

        xaml_controls::Grid^ rootPanel = nullptr;
        xaml_controls::TextBlock^ dateText = nullptr;

        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
            cp->MinDate = ConvertToDateTime(1, 2000, 1, 1);
            cp->MaxDate = ConvertToDateTime(1, 2002, 1, 1);
            cp->Date = firstDate;
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);

            Platform::String^ expected = shortDateFormatter->Format(firstDate);
            LOG_OUTPUT(L"Simulation off. actual text: %s, expected short date: %s.", dateText->Text->Data(), expected->Data());
            VERIFY_ARE_EQUAL(expected, dateText->Text);
        });

        // Nested inside the first override, so it's undone first and the flag ends up back at its original state.
        RuntimeEnabledFeatureOverride simulateShortDateFailureOn(
            RuntimeFeatureBehavior::RuntimeEnabledFeature::SimulateShortDateFormatterFailureForTest, true);

        RunOnUIThread([&]()
        {
            // Changing the date formats it again, now through the fallback.
            cp->Date = secondDate;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            Platform::String^ expected = fallbackFormatter->Format(secondDate);
            Platform::String^ shortDate = shortDateFormatter->Format(secondDate);
            LOG_OUTPUT(L"Simulation on. actual text: %s, expected fallback: %s, short date: %s.", dateText->Text->Data(), expected->Data(), shortDate->Data());
            VERIFY_ARE_EQUAL(expected, dateText->Text);

            // The text alone can't tell the two formats apart if the user's short date format
            // matches the fallback, so only assert the difference when there is one.
            if (shortDate != expected)
            {
                VERIFY_ARE_NOT_EQUAL(shortDate, dateText->Text);
            }
            else
            {
                LOG_OUTPUT(L"The short date and the fallback format the same in this locale.");
            }
        });
    }

    void CalendarDatePickerIntegrationTests::SettingCalendarIdentifierChangesDateFormat()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        xaml_controls::TextBlock^ dateText = nullptr;

        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
            cp->MinDate = ConvertToDateTime(1, 2000, 1, 1);
            cp->MaxDate = ConvertToDateTime(1, 2002, 1, 1);
            cp->Date = ConvertToDateTime(1, 2001, 1, 1);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            cp->DateFormat = "{dayofweek.full}, {month.full} {day.integer}, {year.full}";   // equivalent to "longdate"
            cp->UpdateLayout();

            cp->CalendarIdentifier = ::Windows::Globalization::CalendarIdentifiers::Taiwan;

            LOG_OUTPUT(L"actual text: %s.", dateText->Text->Data());
            VERIFY_IS_TRUE(dateText->Text == L"Monday, January 1, 90");
        });

    }

    void CalendarDatePickerIntegrationTests::PressingDoesNotOpenMenuFlyout()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::TextBlock^ dateText = nullptr;
        xaml_controls::Primitives::FlyoutBase^ flyout = nullptr;

        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        auto gridPointerPressedEvent = std::make_shared<Event>();
        auto gridPointerPressedRegistration = CreateSafeEventRegistration(xaml::UIElement, PointerPressed);

        CreateTestResources(rootPanel);

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
            cp->MinDate = ConvertToDateTime(1, 2000, 1, 1);
            cp->MaxDate = ConvertToDateTime(1, 2002, 1, 1);
            cp->Date = ConvertToDateTime(1, 2001, 1, 1);

            gridPointerPressedRegistration.Attach(rootPanel, ref new Microsoft::UI::Xaml::Input::PointerEventHandler(
                [gridPointerPressedEvent]
            (Platform::Object^ sender, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs^ args)
            {
                gridPointerPressedEvent->Set();
            }));
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::Grid^>(helper.GetTemplateChild(L"Root"));
            dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));

            VERIFY_IS_NOT_NULL(root);
            VERIFY_IS_NOT_NULL(dateText);

            flyout = xaml_controls::Primitives::FlyoutBase::GetAttachedFlyout(root);
            VERIFY_IS_NOT_NULL(flyout);
        });
        TestServices::WindowHelper->WaitForIdle();

        helper.PrepareOpenedEvent();

        TestServices::InputHelper->Tap(dateText);

        helper.WaitForOpened();

        TestServices::WindowHelper->WaitForIdle();
        helper.PrepareClosedEvent();

        RunOnUIThread([&]()
        {
            // close the flyout before exiting.
            flyout->Hide();
        });
        helper.WaitForClosed();

        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_FALSE(gridPointerPressedEvent->HasFired());
    }

    void CalendarDatePickerIntegrationTests::ValidateUIElementTree()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ rootPanel = nullptr;

        CalendarDatePickerHelper helper;

        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cdp = helper.GetCalendarDatePicker();

        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
                L"      Width='400' Height='400' VerticalAlignment='Top' HorizontalAlignment='Left' Background='Black'/> "));

            test_infra::TestServices::WindowHelper->WindowContent = rootPanel;
        });

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cdp);
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        // The mouse can still be where an earlier test or process left it. If that is over the CalendarDatePicker, the
        // tree has the PointerOver background. Move it to an empty part of the panel.
        PointerMoveWaiter pointerMoves;
        RunOnUIThread([&]()
        {
            pointerMoves.Attach(rootPanel);
        });
        pointerMoves.MoveMouseAndWait(rootPanel);

        RunOnUIThread([&]()
        {
            cdp->Focus(Microsoft::UI::Xaml::FocusState::Pointer);
        });

        TestServices::WindowHelper->WaitForIdle();

        TestServices::Utilities->VerifyUIElementTree();
    }

    void CalendarDatePickerIntegrationTests::ValidateVisualStates()
    {
        WUCRenderingScopeGuard guard(DCompRendering::WUCCompleteSynchronousCompTree, false /*resizeWindow*/);

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        xaml_controls::StackPanel^ rootPanel = nullptr;

        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cpNormal = helper.GetCalendarDatePicker();
#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cpLeftHeader = nullptr;
#endif
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cpPressed = nullptr;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cpPointerOver = nullptr;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cpDisabled = nullptr;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cpFocused = nullptr;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cpSelected = nullptr;

        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
                L"      Width='400' Height='400' VerticalAlignment='Top' HorizontalAlignment='Left' Background='Black'/> "));

            test_infra::TestServices::WindowHelper->WindowContent = rootPanel;
        });



        // load into visual tree
        RunOnUIThread([&]()
        {
#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
            cpLeftHeader = ref new xaml_controls::CalendarDatePicker();
#endif
            cpPressed = ref new xaml_controls::CalendarDatePicker();
            cpPointerOver = ref new xaml_controls::CalendarDatePicker();
            cpDisabled = ref new xaml_controls::CalendarDatePicker();
            cpFocused = ref new xaml_controls::CalendarDatePicker();
            cpSelected = ref new xaml_controls::CalendarDatePicker();

            rootPanel->Children->Append(cpNormal);
#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
            rootPanel->Children->Append(cpLeftHeader);
#endif
            rootPanel->Children->Append(cpPressed);
            rootPanel->Children->Append(cpPointerOver);
            rootPanel->Children->Append(cpDisabled);
            rootPanel->Children->Append(cpFocused);
            rootPanel->Children->Append(cpSelected);

            cpNormal->Header = L"Normal";
#if WI_IS_FEATURE_PRESENT(Feature_HeaderPlacement)
            cpLeftHeader->Header = L"Left Header";
            cpLeftHeader->HeaderPlacement = xaml_controls::ControlHeaderPlacement::Left;
#endif
            cpPressed->Header = L"Pressed";
            cpPointerOver->Header = L"PointerOver";
            cpDisabled->Header = L"Disabled";
            cpFocused->Header = L"Focused";
            cpSelected->Header = L"Selected";
        });

        helper.WaitForLoaded();

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            //cpNormal stays in common state
            VisualStateManager::GoToState(cpPressed, "Pressed", true);
            VisualStateManager::GoToState(cpPointerOver, "PointerOver", true);
            VisualStateManager::GoToState(cpDisabled, "Disabled", true);
            VisualStateManager::GoToState(cpFocused, "Focused", true);
            VisualStateManager::GoToState(cpSelected, "Selected", true);
        });

        TestServices::WindowHelper->WaitForIdle();

        TestServices::Utilities->VerifyMockDCompOutput(MockDComp::SurfaceComparison::NoComparison);
    }

    void CalendarDatePickerIntegrationTests::DonotResizeCalendarView()
    {
        TestCleanupWrapper cleanup;

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        xaml_controls::Grid^ rootPanel = nullptr;

        CalendarDatePickerHelper helper;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<xaml_controls::Grid^> (xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
                L"      Width='200' Height='200' VerticalAlignment='Top' HorizontalAlignment='Left' Background='Black'/> "));
            rootPanel->Children->Append(cp);
            test_infra::TestServices::WindowHelper->WindowContent = rootPanel;
            cp->IsCalendarOpen = true;
            // there is not enough space to show the flyout, before this fix, the flyoutpresenter's content will be clipped
            cp->HorizontalAlignment = xaml::HorizontalAlignment::Center;
            cp->VerticalAlignment = xaml::VerticalAlignment::Center;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(rootPanel->XamlRoot);
            VERIFY_ARE_EQUAL(popups->Size, 1u);
            auto popup = popups->GetAt(0);
            auto presenter = safe_cast<xaml::FrameworkElement^>(popup->Child);
            LOG_OUTPUT(L"actual height: %lf. expected height: 332.", presenter->ActualHeight);
            // was 284 before this fix, the calendarview is clipped.
            VERIFY_ARE_EQUAL(presenter->ActualHeight, 352);

            cp->IsCalendarOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void CalendarDatePickerIntegrationTests::CanPresetDate()
    {
        TestCleanupWrapper cleanup;

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        xaml_controls::Grid^ rootPanel = nullptr;

        CalendarDatePickerHelper helper;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();
        xaml_controls::CalendarView^ calendarView = nullptr;
        xaml_controls::TextBlock^ dateText = nullptr;

        CreateTestResources(rootPanel);
        auto date1 = ConvertToDateTime(1, 2000, 10, 21);
        auto date2 = ConvertToDateTime(1, 2003, 1, 1);
        // load into visual tree
        RunOnUIThread([&]()
        {
            rootPanel->Children->Append(cp);
            cp->Date = date1;
            cp->IsCalendarOpen = true;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(helper.GetTemplateChild(L"Root"));
            VERIFY_IS_NOT_NULL(root);

            auto flyout = xaml_controls::Primitives::FlyoutBase::GetAttachedFlyout(root);
            VERIFY_IS_NOT_NULL(flyout);

            auto content = safe_cast<xaml_controls::Flyout^>(flyout)->Content;
            calendarView = safe_cast<xaml_controls::CalendarView^>(content);
            VERIFY_IS_NOT_NULL(calendarView);

            dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));

            VERIFY_IS_NOT_NULL(dateText);
        });

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"actual text: %s.", dateText->Text->Data());
            
            // U+200E is the left-to-right mark Unicode character.
            VERIFY_IS_TRUE(dateText->Text == L"\u200E10\u200E/\u200E21\u200E/\u200E2000");

            VERIFY_ARE_EQUAL(calendarView->SelectedDates->Size, 1u);
            VERIFY_ARE_EQUAL(calendarView->SelectedDates->GetAt(0).UniversalTime, date1.UniversalTime);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            cp->Date = nullptr;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"actual text: %s.", dateText->Text->Data());
            // clear the Date property will display placehoder text.
            VERIFY_IS_TRUE(dateText->Text == cp->PlaceholderText);

            VERIFY_ARE_EQUAL(calendarView->SelectedDates->Size, 0u);
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            cp->Date = date2;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"actual text: %s.", dateText->Text->Data());
            
            // U+200E is the left-to-right mark Unicode character.
            VERIFY_IS_TRUE(dateText->Text == L"\u200E1\u200E/\u200E1\u200E/\u200E2003");

            VERIFY_ARE_EQUAL(calendarView->SelectedDates->Size, 1u);
            VERIFY_ARE_EQUAL(calendarView->SelectedDates->GetAt(0).UniversalTime, date2.UniversalTime);

            cp->IsCalendarOpen = false;
        });


        TestServices::WindowHelper->WaitForIdle();
    }

    void CalendarDatePickerIntegrationTests::VerifyTwoWayBinding()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::StackPanel^ rootPanel = nullptr;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cdp1 = nullptr;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cdp2 = nullptr;
        auto date1 = ConvertToDateTime(1, 2000, 1, 1);
        auto date2 = ConvertToDateTime(1, 2000, 1, 2);

        RunOnUIThread([&]()
        {
            rootPanel = safe_cast<xaml_controls::StackPanel^> (xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' "
                L"      Width='400' Height='400' VerticalAlignment='Top' HorizontalAlignment='Left' Background='Black'> "
                L"    <CalendarDatePicker x:Name='cdp1'/>"
                L"    <CalendarDatePicker x:Name='cdp2' Date='{Binding ElementName=cdp1, Path=Date, Mode=TwoWay}'/>"
                L"</StackPanel>"
                ));

            test_infra::TestServices::WindowHelper->WindowContent = rootPanel;
        });

        TestServices::WindowHelper->WaitForIdle();

        // load into visual tree
        RunOnUIThread([&]()
        {
            cdp1 = safe_cast<xaml_controls::CalendarDatePicker^>(rootPanel->Children->GetAt(0));
            cdp2 = safe_cast<xaml_controls::CalendarDatePicker^>(rootPanel->Children->GetAt(1));
            cdp1->Date = date1;
            // due to a known issue:{Binding} doesn't work on nullable properties when source is null
            // we can't test the scenario that cdp1->Date is null
            CalendarHelper::DumpDate(cdp1->Date->Value, L"Changing cdp1.Date to");
            CalendarHelper::DumpDate(cdp2->Date->Value, L"Now cdp2.Date is");
            VERIFY_ARE_EQUAL(cdp1->Date->Value.UniversalTime, cdp2->Date->Value.UniversalTime);

            cdp2->Date = date2;
            CalendarHelper::DumpDate(cdp2->Date->Value, L"Changing cdp2.Date to");
            CalendarHelper::DumpDate(cdp1->Date->Value, L"Now cdp1.Date is");
            VERIFY_ARE_EQUAL(cdp1->Date->Value.UniversalTime, cdp2->Date->Value.UniversalTime);
        });

    }

    void CalendarDatePickerIntegrationTests::TestDateChangedEventWhenAssignDateToSameValue()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Grid^ rootPanel = nullptr;
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = nullptr;

        CreateTestResources(rootPanel);
        auto date = ConvertToDateTime(1, 2000, 1, 1);

        // load into visual tree
        RunOnUIThread([&]()
        {
            cp = ref new Microsoft::UI::Xaml::Controls::CalendarDatePicker();
            cp->Date = date;

            rootPanel->Children->Append(cp);
        });

        TestServices::WindowHelper->WaitForIdle();

        auto dateChangedEvent = std::make_shared<Event>();
        auto dateChangedRegistration = CreateSafeEventRegistration(xaml_controls::CalendarDatePicker, DateChanged);

        dateChangedRegistration.Attach(cp, ref new wf::TypedEventHandler<Microsoft::UI::Xaml::Controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateChangedEventArgs^>(
            [dateChangedEvent](xaml_controls::CalendarDatePicker^ sender, xaml_controls::CalendarDatePickerDateChangedEventArgs^ args)
            {
                dateChangedEvent->Set();
            }));

        RunOnUIThread([&]()
        {
            cp->Date = date;
        });

        TestServices::WindowHelper->WaitForIdle();

        // should not raise DateChanged event because we set the same date to cp->Date.
        VERIFY_IS_FALSE(dateChangedEvent->HasFired());
    }

    void CalendarDatePickerIntegrationTests::ValidateOverlayBrush()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::CalendarDatePicker^ calendarDatePicker = nullptr;

        RunOnUIThread([&]()
        {
            calendarDatePicker = ref new xaml_controls::CalendarDatePicker();
            calendarDatePicker->LightDismissOverlayMode = xaml_controls::LightDismissOverlayMode::On;

            TestServices::WindowHelper->WindowContent = calendarDatePicker;
        });
        TestServices::WindowHelper->WaitForIdle();

        TestServices::InputHelper->Tap(calendarDatePicker);
        TestServices::WindowHelper->WaitForIdle();

        xaml_primitives::FlyoutBase^ flyout = nullptr;
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(calendarDatePicker, 0));
            flyout = xaml_primitives::FlyoutBase::GetAttachedFlyout(root);
            THROW_IF_NULL_WITH_MSG(flyout, L"An overlay element should exist for the flyout.");
        });

        FlyoutHelper::ValidateOpenFlyoutOverlayBrush(L"CalendarDatePickerLightDismissOverlayBackground");

        FlyoutHelper::HideFlyout(flyout);
    }

    void CalendarDatePickerIntegrationTests::VerifyEditableModeDefaultAndToggle()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        RunOnUIThread([&]()
        {
            // Add an implicit TextBox style on rootPanel to ensure EditableText's explicit keyed style
            // and Margin="0" isolate it from app-level implicit TextBox styles.
            auto implicitStyleDict = safe_cast<xaml::ResourceDictionary^>(xaml_markup::XamlReader::Load(
                L"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <Style TargetType='TextBox'>"
                L"    <Setter Property='Margin' Value='40' />"
                L"    <Setter Property='MaxWidth' Value='48' />"
                L"  </Style>"
                L"</ResourceDictionary>"));
            rootPanel->Resources->MergedDictionaries->Append(implicitStyleDict);

            VERIFY_IS_FALSE(cp->IsEditable);
            VERIFY_ARE_EQUAL(std::wstring(cp->Text->Data()), std::wstring(L""));
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // When IsEditable is false, EditableText and CalendarButtonOverlay must NOT be realized.
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(cp, L"CalendarButtonOverlay"));

            auto dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));
            VERIFY_IS_NOT_NULL(dateText);
            VERIFY_ARE_EQUAL(dateText->Visibility, xaml::Visibility::Visible);

            cp->IsEditable = true;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto editableText = dynamic_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            auto overlay = dynamic_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(cp, L"CalendarButtonOverlay"));
            auto dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));

            VERIFY_IS_NOT_NULL(editableText);
            VERIFY_IS_NOT_NULL(overlay);
            VERIFY_IS_NOT_NULL(editableText->Style);
            VERIFY_ARE_EQUAL(editableText->Margin.Left, 0.0);
            VERIFY_ARE_EQUAL(editableText->Margin.Top, 0.0);
            VERIFY_ARE_EQUAL(editableText->Margin.Right, 0.0);
            VERIFY_ARE_EQUAL(editableText->Margin.Bottom, 0.0);
            VERIFY_IS_TRUE(editableText->MaxWidth > 48.0);
            VERIFY_ARE_EQUAL(editableText->Visibility, xaml::Visibility::Visible);
            VERIFY_ARE_EQUAL(overlay->Visibility, xaml::Visibility::Visible);
            VERIFY_ARE_EQUAL(dateText->Visibility, xaml::Visibility::Collapsed);

            cp->IsEditable = false;
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto editableText = dynamic_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            auto overlay = dynamic_cast<xaml_controls::Border^>(TreeHelper::GetVisualChildByName(cp, L"CalendarButtonOverlay"));
            auto dateText = safe_cast<xaml_controls::TextBlock^>(helper.GetTemplateChild(L"DateText"));

            VERIFY_IS_NOT_NULL(editableText);
            VERIFY_IS_NOT_NULL(overlay);
            VERIFY_ARE_EQUAL(editableText->Visibility, xaml::Visibility::Collapsed);
            VERIFY_ARE_EQUAL(overlay->Visibility, xaml::Visibility::Collapsed);
            VERIFY_ARE_EQUAL(dateText->Visibility, xaml::Visibility::Visible);
        });
    }

    void CalendarDatePickerIntegrationTests::VerifyEditableTextParsingAndKeyboarding()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        // Nest inside a StackPanel to also cover nested F4/Alt+Down flyout closing.
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            cp->IsEditable = true;
            panel->Children->Append(cp);
            rootPanel->Children->Append(panel);
        });

        helper.WaitForLoaded();
        TestServices::WindowHelper->WaitForIdle();

        // 1. Setting Text to ISO-8601 parses Date and updates EditableText.
        RunOnUIThread([&]()
        {
            cp->Text = L"2025-06-15";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(cp->Date);
            ::Windows::Globalization::Calendar^ cal = ref new ::Windows::Globalization::Calendar();
            cal->SetDateTime(cp->Date->Value);
            VERIFY_ARE_EQUAL(cal->Year, 2025);
            VERIFY_ARE_EQUAL(cal->Month, 6);
            VERIFY_ARE_EQUAL(cal->Day, 15);

            auto editableText = safe_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            VERIFY_ARE_EQUAL(std::wstring(editableText->Text->Data()), std::wstring(cp->Text->Data()));
        });

        // 2. Typing into EditableText + Enter commits; Escape reverts uncommitted edits.
        RunOnUIThread([&]()
        {
            auto editableText = safe_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            editableText->Focus(xaml::FocusState::Programmatic);
            editableText->Text = L"2026-03-20";
        });

        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_enter#$u$_enter#");
        TestServices::WindowHelper->WaitForIdle();

        std::wstring committedText;
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(cp->Date);
            ::Windows::Globalization::Calendar^ cal = ref new ::Windows::Globalization::Calendar();
            cal->SetDateTime(cp->Date->Value);
            VERIFY_ARE_EQUAL(cal->Year, 2026);
            VERIFY_ARE_EQUAL(cal->Month, 3);
            VERIFY_ARE_EQUAL(cal->Day, 20);
            committedText = cp->Text->Data();

            auto editableText = safe_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            editableText->Text = L"uncommitted-garbage";
        });

        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_esc#$u$_esc#");
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto editableText = safe_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            VERIFY_ARE_EQUAL(std::wstring(editableText->Text->Data()), committedText);
            VERIFY_ARE_EQUAL(std::wstring(cp->Text->Data()), committedText);

            // Place caret at index 0 (not at end) so PreviewKeyDown intercepts Alt+Down before TextBox.
            editableText->SelectionStart = 0;
            editableText->SelectionLength = 0;
        });

        TestServices::WindowHelper->WaitForIdle();

        // 3. Alt+Down opens calendar even when caret is at start; F4 closes flyout even when nested in a panel.
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_alt#$d$_down#$u$_down#$u$_alt#");
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(cp->IsCalendarOpen);
        });

        TestServices::KeyboardHelper->PressKeySequence(L"$d$_f4#$u$_f4#");
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(cp->IsCalendarOpen);

            // 4. Setting Text to whitespace clears Date to nullptr and normalizes Text to "".
            cp->Text = L"   ";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(cp->Date);
            VERIFY_ARE_EQUAL(std::wstring(cp->Text->Data()), std::wstring(L""));
        });
    }

    void CalendarDatePickerIntegrationTests::VerifyDateValidationErrorInvalidAndOutOfRange()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        int validationErrorCount = 0;
        std::wstring lastErrorText;
        HRESULT lastErrorHr = S_OK;
        bool shouldThrow = false;

        RunOnUIThread([&]()
        {
            cp->IsEditable = true;
            cp->MinDate = ConvertToDateTime(1, 2025, 1, 1);
            cp->MaxDate = ConvertToDateTime(1, 2025, 12, 31);
            cp->Date = ConvertToDateTime(1, 2025, 6, 15);
            cp->DateValidationError += ref new wf::TypedEventHandler<xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateValidationErrorEventArgs^>(
                [&](xaml_controls::CalendarDatePicker^ sender, xaml_controls::CalendarDatePickerDateValidationErrorEventArgs^ args)
                {
                    ++validationErrorCount;
                    lastErrorText = args->Text->Data();
                    lastErrorHr = args->Exception.Value;
                    args->ThrowException = shouldThrow;
                });
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();
        TestServices::WindowHelper->WaitForIdle();

        std::wstring initialFormattedText;
        RunOnUIThread([&]()
        {
            initialFormattedText = cp->Text->Data();
            cp->Text = L"not-a-date";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(validationErrorCount, 1);
            VERIFY_ARE_EQUAL(lastErrorText, std::wstring(L"not-a-date"));
            VERIFY_IS_TRUE(FAILED(lastErrorHr));
            VERIFY_ARE_EQUAL(std::wstring(cp->Text->Data()), initialFormattedText);
            VERIFY_IS_NOT_NULL(cp->Date);

            // Out-of-range date (before MinDate) must fire DateValidationError with E_BOUNDS.
            cp->Text = L"2024-12-31";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(validationErrorCount, 2);
            VERIFY_ARE_EQUAL(lastErrorText, std::wstring(L"2024-12-31"));
            VERIFY_ARE_EQUAL(lastErrorHr, E_BOUNDS);
            VERIFY_ARE_EQUAL(std::wstring(cp->Text->Data()), initialFormattedText);

            ::Windows::Globalization::Calendar^ cal = ref new ::Windows::Globalization::Calendar();
            cal->SetDateTime(cp->Date->Value);
            VERIFY_ARE_EQUAL(cal->Year, 2025);
            VERIFY_ARE_EQUAL(cal->Month, 6);
            VERIFY_ARE_EQUAL(cal->Day, 15);

            // ThrowException = true propagates HRESULT exception to caller.
            shouldThrow = true;
            bool threw = false;
            try
            {
                cp->Text = L"2026-01-01";
            }
            catch (Platform::Exception^ ex)
            {
                threw = true;
                VERIFY_ARE_EQUAL(ex->HResult, E_BOUNDS);
            }
            VERIFY_IS_TRUE(threw);
            VERIFY_ARE_EQUAL(validationErrorCount, 3);
        });
    }

    void CalendarDatePickerIntegrationTests::VerifyNonGregorianIsoAndUmAlQuraClamping()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        int validationErrorCount = 0;

        RunOnUIThread([&]()
        {
            cp->CalendarIdentifier = L"UmAlQuraCalendar";
            cp->IsEditable = true;
            cp->DateValidationError += ref new wf::TypedEventHandler<xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateValidationErrorEventArgs^>(
                [&](xaml_controls::CalendarDatePicker^ sender, xaml_controls::CalendarDatePickerDateValidationErrorEventArgs^ args)
                {
                    ++validationErrorCount;
                });
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Valid Gregorian ISO date must convert via Gregorian calendar without throwing on default MaxDate.
            cp->Text = L"2025-07-04";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(validationErrorCount, 0);
            VERIFY_IS_NOT_NULL(cp->Date);

            // Verify absolute DateTime corresponds to Gregorian 2025-07-04.
            ::Windows::Globalization::Calendar^ greg = ref new ::Windows::Globalization::Calendar(
                ref new Platform::Collections::Vector<Platform::String^>({ L"en-US" }),
                L"GregorianCalendar",
                L"24HourClock");
            greg->SetDateTime(cp->Date->Value);
            VERIFY_ARE_EQUAL(greg->Year, 2025);
            VERIFY_ARE_EQUAL(greg->Month, 7);
            VERIFY_ARE_EQUAL(greg->Day, 4);

            // Out-of-UmAlQura-range date must raise DateValidationError rather than throwing from SetDateTime.
            cp->Text = L"2150-01-01";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(validationErrorCount, 1);
        });
    }

    void CalendarDatePickerIntegrationTests::VerifyDateFormatOrderAndReentrancy()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();

        CreateTestResources(rootPanel);

        RunOnUIThread([&]()
        {
            cp->Language = L"en-US";
            cp->DateFormat = L"{day.integer(2)}/{month.integer(2)}/{year.full}";
            cp->IsEditable = true;
            rootPanel->Children->Append(cp);
        });

        helper.WaitForLoaded();
        TestServices::WindowHelper->WaitForIdle();

        // 1. With DMY DateFormat under en-US Language, "05/12/2026" must parse as 5 December 2026 (not May 12).
        RunOnUIThread([&]()
        {
            cp->Text = L"05/12/2026";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(cp->Date);
            ::Windows::Globalization::Calendar^ cal = ref new ::Windows::Globalization::Calendar();
            cal->SetDateTime(cp->Date->Value);
            VERIFY_ARE_EQUAL(cal->Year, 2026);
            VERIFY_ARE_EQUAL(cal->Month, 12);
            VERIFY_ARE_EQUAL(cal->Day, 5);
        });

        // 2. Re-entrant Text assignment from DateValidationError callback must be honored and not reverted.
        RunOnUIThread([&]()
        {
            cp->DateValidationError += ref new wf::TypedEventHandler<xaml_controls::CalendarDatePicker^, xaml_controls::CalendarDatePickerDateValidationErrorEventArgs^>(
                [](xaml_controls::CalendarDatePicker^ sender, xaml_controls::CalendarDatePickerDateValidationErrorEventArgs^ args)
                {
                    sender->Text = L"2026-08-19";
                });
            cp->Text = L"invalid-trigger";
        });

        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(cp->Date);
            ::Windows::Globalization::Calendar^ cal = ref new ::Windows::Globalization::Calendar();
            cal->SetDateTime(cp->Date->Value);
            VERIFY_ARE_EQUAL(cal->Year, 2026);
            VERIFY_ARE_EQUAL(cal->Month, 8);
            VERIFY_ARE_EQUAL(cal->Day, 19);

            auto editableText = safe_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            VERIFY_ARE_EQUAL(std::wstring(editableText->Text->Data()), std::wstring(cp->Text->Data()));
        });
    }

    void CalendarDatePickerIntegrationTests::VerifyEditableFocusRoutingAndReverseTab()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ rootPanel = nullptr;
        CalendarDatePickerHelper helper;
        helper.PrepareLoadedEvent();
        Microsoft::UI::Xaml::Controls::CalendarDatePicker^ cp = helper.GetCalendarDatePicker();
        xaml_controls::Button^ prevButton = nullptr;
        xaml_controls::Button^ nextButton = nullptr;

        CreateTestResources(rootPanel);

        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            prevButton = ref new xaml_controls::Button();
            prevButton->Content = L"Prev";
            nextButton = ref new xaml_controls::Button();
            nextButton->Content = L"Next";

            cp->IsEditable = true;
            panel->Children->Append(prevButton);
            panel->Children->Append(cp);
            panel->Children->Append(nextButton);
            rootPanel->Children->Append(panel);
        });

        helper.WaitForLoaded();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(prevButton->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        // Tab forward from prevButton must focus EditableText directly.
        TestServices::KeyboardHelper->Tab();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto editableText = safe_cast<xaml_controls::TextBox^>(TreeHelper::GetVisualChildByName(cp, L"EditableText"));
            auto focused = xaml_input::FocusManager::GetFocusedElement(cp->XamlRoot);
            LOG_OUTPUT(L"After Tab, focused element: %ws, EditableText FocusState: %d",
                focused ? focused->GetType()->FullName->Data() : L"(null)",
                static_cast<int>(editableText->FocusState));
            VERIFY_ARE_NOT_EQUAL(editableText->FocusState, xaml::FocusState::Unfocused);
            VERIFY_IS_TRUE(focused != nullptr && focused->Equals(editableText));
        });

        // Shift+Tab must escape back to prevButton (not bounce back into EditableText).
        TestServices::KeyboardHelper->ShiftTab();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto focused = xaml_input::FocusManager::GetFocusedElement(cp->XamlRoot);
            LOG_OUTPUT(L"After Shift+Tab, focused element: %ws, prevButton FocusState: %d",
                focused ? focused->GetType()->FullName->Data() : L"(null)",
                static_cast<int>(prevButton->FocusState));
            VERIFY_ARE_NOT_EQUAL(prevButton->FocusState, xaml::FocusState::Unfocused);
            VERIFY_IS_TRUE(focused != nullptr && focused->Equals(prevButton));
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Enterprise::CalendarDatePicker






