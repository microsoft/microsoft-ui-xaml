// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Vsm {

    class VisualTransitionInterruptIntegrationTests : public WEX::TestClass<VisualTransitionInterruptIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(VisualTransitionInterruptIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(InterruptedVisualTransitionStopsAndTargetStateApplies)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that going to another state while a VisualTransition storyboard is running stops the transition animations, applies the new state's setters and makes the new state current, and that the same transition starts again and is stopped again on two later interruptions.")
        END_TEST_METHOD()
    };

} } } } } }
