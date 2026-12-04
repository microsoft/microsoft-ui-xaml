// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

        // Covers VisualStateManager.GoToState with an empty state name on controls whose templates come from
        // compiled (optimized) markup and on templates without any visual state groups.
        class OptimizedVisualStateManagerIntegrationTests : public WEX::TestClass<OptimizedVisualStateManagerIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(OptimizedVisualStateManagerIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(VerifyGoToStateWithEmptyNameOnOptimizedVsm)
                TEST_METHOD_PROPERTY(L"Description", L"GoToState with an empty state name returns false and changes nothing, both before and after a default-styled Button's visual state groups are materialized and on a template without visual state groups; named states keep working afterwards.")
            END_TEST_METHOD()
        };

} } } } }
