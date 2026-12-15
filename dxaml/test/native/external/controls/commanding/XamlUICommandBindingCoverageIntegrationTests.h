// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

    // XamlUICommand property bindings when a control's command is replaced.
    class XamlUICommandBindingCoverageIntegrationTests : public WEX::TestClass<XamlUICommandBindingCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlUICommandBindingCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCommandReplacementClearsOnlyBindingsToOldCommand)
            TEST_METHOD_PROPERTY(L"Description", L"A command with an empty accelerator collection leaves the button's accelerators alone; replacing the command clears app bindings to the old command only (Content and the effective-value-checked HelpText).")
        END_TEST_METHOD()
    };

} } } } } }