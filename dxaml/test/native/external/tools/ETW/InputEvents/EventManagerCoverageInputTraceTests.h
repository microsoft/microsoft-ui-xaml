// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools { namespace ETW { namespace InputEvents {

class EventManagerCoverageInputTraceTests : public WEX::TestClass<EventManagerCoverageInputTraceTests>
{
public:
    BEGIN_TEST_CLASS(EventManagerCoverageInputTraceTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")

        TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"e22a917c-ad18-4a09-bff9-d3ca3e5ee0b8")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(PointerAndGestureInputEventsAreTracedWhenProviderEnabled)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that mouse pointer events and the Tapped, DoubleTapped and RightTapped gestures emit their Begin and End input traces only while those events are raised.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ManipulationInputEventsAreTracedWhenProviderEnabled)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse drag emits the ManipulationStarting, Started, Delta and Completed Begin and End input traces, and that a click on the same element raises ManipulationStarting but emits no ManipulationStarted or ManipulationDelta traces.")
    END_TEST_METHOD()
};

} } } } } } }
