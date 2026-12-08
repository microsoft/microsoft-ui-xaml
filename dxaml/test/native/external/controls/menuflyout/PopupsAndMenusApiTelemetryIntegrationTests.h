// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MenuFlyout {

    // Public API call telemetry (Microsoft-Windows-XAML ETW) emitted by menu, flyout, command bar and dialog deferral calls.
    class PopupsAndMenusApiTelemetryIntegrationTests : public WEX::TestClass<PopupsAndMenusApiTelemetryIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PopupsAndMenusApiTelemetryIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySubMenuOwnerCallsEmitPublicApiTelemetry)
            TEST_METHOD_PROPERTY(L"Description", L"Expanding, delay-closing (cancelled and not) and tree-closing MenuFlyoutSubItem and SplitMenuFlyoutItem sub menus has the expected effects and writes start (HR 0) and stop (result) PublicApiCall events for each sub menu owner and presenter call, including failing wrong-thread calls on both owners. The expected events deliberately include the internal sub menu calls (prepare, close peers, position, direction, automation expand/collapse, close) that the product routes through the generated traced wrappers, which are coverage targets.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFlyoutCommandBarAndDeferralCallsEmitPublicApiTelemetry)
            TEST_METHOD_PROPERTY(L"Description", L"Flyout ShowAt (with options), ShowAttachedFlyout, Hide and date/time picker placement, a Button.Flyout accelerator, closing a CommandBar menu, the bottom CommandBar query and a ContentDialog closing deferral have the expected effects and write start (HR 0) and stop (result) PublicApiCall events, including a failing ShowAttachedFlyout. The expected events deliberately include the internal CreatePresenter and OnProcessKeyboardAccelerators calls made through the generated traced wrappers, which are coverage targets.")
        END_TEST_METHOD()
    };

} } } } } }
