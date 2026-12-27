// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace CalendarView {

    class CalendarViewGenerationCoverageIntegrationTests : public WEX::TestClass<CalendarViewGenerationCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CalendarViewGenerationCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"8e2c4a19-d35b-4f60-b7a8-0c91e5d6f274")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCalendarPanelItemContainerMappingRoundTrip)
            TEST_METHOD_PROPERTY(L"Description", L"Verify the IItemContainerMapping of the month view CalendarPanel: index and item of a realized day item, the container found again from its date, and no container for a date that is not realized.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCalendarPanelInternalLayoutPropertiesViaSetterProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that the CalendarPanel Orientation and CacheLength properties obtained from Setter.Property change how the month view panel stacks and realizes its day items, and that an orientation change keeps the leading visible day in the leading column.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDayItemChangingArgsInterfaceIdentity)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that the CalendarViewDayItemChanging event args report their runtime class and public interface, and that every interface they report resolves to the same object.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDayItemChangingArgsCallsEmitPublicApiCallEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that RegisterUpdateCallback (with and without a phase, and with a null callback) and the args lifetime reset write PublicApiCall start events and stop events with the call's result, and that a phased callback runs in the requested phase.")
        END_TEST_METHOD()

    private:
    };

} } } } } }
