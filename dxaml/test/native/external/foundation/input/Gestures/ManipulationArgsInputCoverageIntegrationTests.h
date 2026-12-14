// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Gestures {

        class ManipulationArgsInputCoverageIntegrationTests : public WEX::TestClass<ManipulationArgsInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ManipulationArgsInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"32301317-5c46-4350-8af6-a06552076e89;3192b2bd-30c5-4c19-a6c1-9856b940df63")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(DefaultManipulationCompletedArgsReportIdentityValues)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that app-created ManipulationCompletedRoutedEventArgs report no container, an identity cumulative delta, zero velocities, a writable Handled flag, its type identity, and reject cross-thread reads.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(MouseManipulationCompletedReportsCumulativeAndVelocities)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse drag of an element with translation manipulations raises ManipulationCompleted with the element as container, the dragged distance as cumulative translation and a positive horizontal velocity.")
                TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ManipulationStartingContainerIsUsedAndPivotEnablesRotation)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that the manipulation container chosen in ManipulationStarting is used for the whole mouse manipulation and its positions, and that a one-pointer mouse drag rotates the element only when ManipulationStarting sets a pivot.")
                TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            END_TEST_METHOD()
        };

    } } }
} } } }
