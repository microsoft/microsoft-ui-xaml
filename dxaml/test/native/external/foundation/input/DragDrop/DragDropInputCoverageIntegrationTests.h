// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace DragDrop {

        // Mouse-driven drag and drop event sequencing with deferrals.
        class DragDropInputCoverageIntegrationTests : public WEX::TestClass<DragDropInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(DragDropInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a77e56a5-6336-4de8-840a-6750d0e0239c")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(DragLeaveDeferralHoldsFollowingDragEventsUntilCompleted)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that when a DragLeave handler takes a deferral, the drag events that follow on the newly entered element are raised only after the deferral is completed, and the drop then completes normally.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DragIntoWindowedPopupBeyondContentReachesItsDropTarget)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse drag from the window content, across the transparent part of a windowed popup that extends beyond the content, onto the popup's drop target enters that target once and completes the drop there with the accepted operation, and that every DragEnter on the content was matched by a DragLeave.")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }