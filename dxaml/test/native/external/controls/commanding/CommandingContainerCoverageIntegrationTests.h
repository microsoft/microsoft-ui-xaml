// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include "FeatureFlags.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

#if !WI_IS_FEATURE_PRESENT(Feature_CommandingImprovements)
    // Microsoft.UI.Xaml.Controls.CommandingContainer as shipped while Feature_CommandingImprovements is disabled: its
    // activation factory is still served by Microsoft.UI.Xaml.dll and activates a ContentPresenter.
    class CommandingContainerCoverageIntegrationTests : public WEX::TestClass<CommandingContainerCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CommandingContainerCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyActivatedCommandingContainerHostsContentAndRoutesFocus)
            TEST_METHOD_PROPERTY(L"Description", L"A CommandingContainer activated through its activation factory reports its runtime class, hosts its Content like a ContentPresenter, routes GotFocus from its content to app handlers, and keeps working after leaving and re-entering the tree.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCommandingTargetChangeClearsPreviousTargetsContainer)
            TEST_METHOD_PROPERTY(L"Description", L"When a CommandingContainer's CommandingTarget changes or is cleared, the previous target's CommandingContainer attached property is reset to a null local value (with the feature disabled the container never sets it on a target), while GetValue returns the current target; the container keeps its target, and the target keeps taking focus, after the container leaves and re-enters the tree.")
        END_TEST_METHOD()
    };
#endif

} } } } } }
