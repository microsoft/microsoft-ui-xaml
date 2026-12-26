// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarView {

    class CalendarViewItemsCoverageIntegrationTests : public WEX::TestClass<CalendarViewItemsCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CalendarViewItemsCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"e2d7f914-58a3-4c6b-b0e1-9a46c3d82f57")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDayItemPeerGridSelectionAndScrollItems)
            TEST_METHOD_PROPERTY(L"Description", L"Day item peers report their class name, blackout state, grid spans and containers, the weekday column of cached items, and scroll an item into view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDayItemWithoutCalendarHasNoGridItemPattern)
            TEST_METHOD_PROPERTY(L"Description", L"The peer of a day item that an app created itself, outside of any CalendarView, has no GridItem pattern.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyYearViewItemPeerNameAndScrollIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"A month item peer is named after the month and falls back to the item's text when the name is cleared.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTemplatedDayItemVisualStatesFollowPointer)
            TEST_METHOD_PROPERTY(L"Description", L"A day item with a custom template goes to PointerOver, Pressed and back to Normal on hover, press, pointer capture loss and exit.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRightClickFocusesDayItem)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse right-click on a day item focuses it with pointer focus and handles the right tap.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPhasedDayItemCallbacksHonorRequestedPhases)
            TEST_METHOD_PROPERTY(L"Description", L"CalendarViewDayItemChanging update callbacks are invoked once for each requested phase, including mixed phases and a lower phase requested from a callback.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPhasedCallbacksDuringBackwardScrollAndRecycle)
            TEST_METHOD_PROPERTY(L"Description", L"Phased callbacks keep being delivered after scrolling backward and back, with callbacks requested for recycled items and a focused item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDayItemCanBeChangedAfterItsCalendarIsGone)
            TEST_METHOD_PROPERTY(L"Description", L"A day item that an app keeps after its CalendarView was released can still be blacked out, and has no GridItem pattern.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPendingPhaseWorkIsDiscardedOnXamlShutdown)
            TEST_METHOD_PROPERTY(L"Description", L"Shutting down XAML while day item callbacks are still pending drops them, and a new CalendarView works after XAML is initialized again.")
        END_TEST_METHOD()
    };

} } } } } }
