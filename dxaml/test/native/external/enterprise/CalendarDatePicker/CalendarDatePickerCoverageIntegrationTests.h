// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarDatePicker {

    class CalendarDatePickerCoverageIntegrationTests : public WEX::TestClass<CalendarDatePickerCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CalendarDatePickerCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"c4a81e93-6f25-4b07-9d3a-58e2f71c0b6d")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDisplayRequestsBeforeAndAfterTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"SetDisplayDate made before the template is applied reaches the CalendarView; SetYearDecadeDisplayDimensions made before the calendar was first open, or after that, updates the year view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLightDismissOverlayModeForwardedAfterTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"Changing LightDismissOverlayMode on a loaded CalendarDatePicker updates its calendar flyout.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDeselectingCalendarDateClearsDate)
            TEST_METHOD_PROPERTY(L"Description", L"Selecting a date in the calendar sets Date; clearing the calendar selection sets Date to null and shows the placeholder.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPointerOverStateBetweenHeaderBodyAndFlyout)
            TEST_METHOD_PROPERTY(L"Description", L"The PointerOver state follows the mouse over the picker body and is cleared over the Header and the open calendar.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNestedPickerInHeaderDoesNotLeakTargetClassification)
            TEST_METHOD_PROPERTY(L"Description", L"Hovering a CalendarDatePicker hosted inside another CalendarDatePicker's Header sets PointerOver only on the inner picker and keeps the outer picker Normal.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPointerCaptureLostCancelsPendingOpen)
            TEST_METHOD_PROPERTY(L"Description", L"Losing pointer capture during a mouse press cancels the press, so the release doesn't open the calendar.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHandledInputFromDerivedPickerIsIgnored)
            TEST_METHOD_PROPERTY(L"Description", L"Key and pointer input already handled by a derived picker's override doesn't open the calendar.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAutomationPeerInvokeValueAndPatterns)
            TEST_METHOD_PROPERTY(L"Description", L"The CalendarDatePicker automation peer exposes Invoke and a read-only Value pattern; Invoke opens the calendar and fails when disabled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRetemplateStopsListeningToOldCalendarView)
            TEST_METHOD_PROPERTY(L"Description", L"After a second template is applied, selecting a date in the replaced template's CalendarView leaves Date null without DateChanged, while selecting a date in the new template's CalendarView sets Date and raises DateChanged once.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCalendarOpensAfterCalendarViewStyleChange)
            TEST_METHOD_PROPERTY(L"Description", L"The calendar opens with its default font sizes after a loaded CalendarDatePicker gets a CalendarViewStyle that doesn't set any.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPlaceholderTextUpdatesAtRuntime)
            TEST_METHOD_PROPERTY(L"Description", L"Changing CalendarDatePicker.PlaceholderText at runtime updates DateText when Date is null and preserves formatted date when Date is set.")
        END_TEST_METHOD()
    };

} } } } } }
