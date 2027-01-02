// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TimePicker {

    class TimePickerCoverageIntegrationTests : public WEX::TestClass<TimePickerCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TimePickerCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"9b3e5d72-41c8-4f06-a2d9-7c18e6b05f4a")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySelectorTemplatePopulatesSelectors)
            TEST_METHOD_PROPERTY(L"Description", L"A template with HourPicker/MinutePicker/PeriodPicker ComboBox parts gets the 12-hour items, the MinuteIncrement-based minutes, the selected indices and automation names.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectorSelectionChangesUpdateTime)
            TEST_METHOD_PROPERTY(L"Description", L"Changing the selected index of the hour/minute/period ComboBox parts updates Time on 12-hour and 24-hour clocks.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMinuteIncrementAndTimeCoercionBoundaries)
            TEST_METHOD_PROPERTY(L"Description", L"Midnight keeps hour 0 on a 12-hour clock, MinuteIncrement 0 coerces to whole hours, and out-of-range MinuteIncrement or negative Time values are rejected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidClockIdentifierRevertsToLastValidValue)
            TEST_METHOD_PROPERTY(L"Description", L"An unknown ClockIdentifier fails and the property keeps its last valid value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAltArrowKeysOpenFlyout)
            TEST_METHOD_PROPERTY(L"Description", L"Alt+Down and Alt+Up open the TimePickerFlyout and are handled; other keys or a template without a FlyoutButton don't open it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHostOrderForRtlAndPeriodFirstLocales)
            TEST_METHOD_PROPERTY(L"Description", L"The hour/minute/period fields follow the language's time pattern; right-to-left languages swap hour and minute and flow right to left.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutButtonOnlyTemplateAndRetemplating)
            TEST_METHOD_PROPERTY(L"Description", L"A template with only a FlyoutButton shows the short time as the button content; replacing the template detaches the old parts.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutButtonNameHasTimeAtMidnight)
            TEST_METHOD_PROPERTY(L"Description", L"At midnight the FlyoutButton's automation name has the time that the button shows, on 12-hour and 24-hour clocks, set in markup and set later.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutButtonNameHasTimeAtMidnightWithLongLabel)
            TEST_METHOD_PROPERTY(L"Description", L"The FlyoutButton's automation name has the current label and midnight, not the time before, when both together are longer than MAX_PATH.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutButtonNameHasNoTimeWithoutSelectedTime)
            TEST_METHOD_PROPERTY(L"Description", L"Without a SelectedTime, also after it was cleared, the FlyoutButton's automation name has no time.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAutomationNameFallsBackWithoutHeader)
            TEST_METHOD_PROPERTY(L"Description", L"The automation name is the Header, or a localized default name when there is no Header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutButtonNameFollowsHeaderAndAutomationName)
            TEST_METHOD_PROPERTY(L"Description", L"Changing or clearing the Header or AutomationProperties.Name after load updates the FlyoutButton's automation name.")
        END_TEST_METHOD()
    };

} } } } } }
