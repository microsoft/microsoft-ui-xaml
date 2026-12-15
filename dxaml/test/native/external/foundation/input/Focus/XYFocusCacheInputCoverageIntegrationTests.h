// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Input { namespace Focus {

        class XYFocusCacheInputCoverageIntegrationTests : public WEX::TestClass<XYFocusCacheInputCoverageIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(XYFocusCacheInputCoverageIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a77e56a5-6336-4de8-840a-6750d0e0239c")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(RepeatedDirectionalSearchWithoutCandidateInOneTick)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that repeating a directional search that has no candidate within one UI tick keeps returning no element in all four directions, and that a candidate added later is found after the next tick.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(AutoFocusWeightOverridesApplyToContentRootsCreatedAfterwards)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that with the auto-focus weight overrides enabled and no weights configured, a XAML island created while they are enabled finds no directional candidate and keeps focus, whereas an island created before the overrides finds the element below and moves focus to it.")
                // The weights a content root applies are shared by every content root in the process and are not reset when the overrides are removed, so the test runs in its own process.
                TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
                TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            END_TEST_METHOD()
        };

    } } }
} } } }
