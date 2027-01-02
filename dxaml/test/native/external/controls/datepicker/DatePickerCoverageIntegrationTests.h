// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace DatePicker {

    class DatePickerCoverageIntegrationTests : public WEX::TestClass<DatePickerCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(DatePickerCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"6f0c2a41-3d7e-4b8a-9c51-2e4d8a17b9c3")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySelectorTemplatePopulatesSelectorsAndAutomationNames)
            TEST_METHOD_PROPERTY(L"Description", L"A template with DayPicker/MonthPicker/YearPicker ComboBox parts gets the year, month and day items, the selected indices, the en-US host order and automation names.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectorSelectionChangesUpdateDate)
            TEST_METHOD_PROPERTY(L"Description", L"Changing the selected index of the day/month/year ComboBox parts updates Date (with day clamping) and keeps the time of day.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectorTemplateHostOrderFollowsLocale)
            TEST_METHOD_PROPERTY(L"Description", L"The ComboBox parts are hosted in the order of the language's date pattern, and a hidden field is not hosted.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidYearRangeClearsSelectors)
            TEST_METHOD_PROPERTY(L"Description", L"MinYear later than MaxYear clears the ComboBox items; restoring a valid range regenerates them.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidStringPropertiesRevertToLastValidValue)
            TEST_METHOD_PROPERTY(L"Description", L"An invalid CalendarIdentifier or Day/Month/YearFormat fails and the property keeps its last valid value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFormatRejectedWhenCallbackRefreshesDuringValidation)
            TEST_METHOD_PROPERTY(L"Description", L"An invalid DayFormat is still reverted when a FlowDirection callback changes MinYear while it is applied.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidCalendarAssignedDuringRevertIsReverted)
            TEST_METHOD_PROPERTY(L"Description", L"An invalid CalendarIdentifier assigned by a callback during a revert is reverted too, without unbounded recursion, and date changes still work.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUnusableFormatsShowDefaultFormats)
            TEST_METHOD_PROPERTY(L"Description", L"Unusable Day/Month/YearFormat set without a SelectedDate open and then display with the default formats, also on a DatePickerFlyout; valid formats still apply.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUnusableFormatsKeepOneWayBindings)
            TEST_METHOD_PROPERTY(L"Description", L"Without a SelectedDate, a OneWay Binding on Day/Month/YearFormat survives an unusable source value, the picker opens, and the next valid value applies.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyUnusableFormatsSetBeforeTemplateDoNotFailThePicker)
            TEST_METHOD_PROPERTY(L"Description", L"Unusable formats set before the template is applied show the default formats, and rejecting another one restores the old value without recursing.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutButtonOnlyTemplateAndRetemplating)
            TEST_METHOD_PROPERTY(L"Description", L"A template with only a FlyoutButton shows the short date as the button content; replacing the template detaches the old parts.")
        END_TEST_METHOD()
    };

} } } } } }
