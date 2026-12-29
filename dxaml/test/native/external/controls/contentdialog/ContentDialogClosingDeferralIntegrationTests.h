// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ContentDialog {

    // Deferrals taken from ContentDialog.Closing.
    class ContentDialogClosingDeferralIntegrationTests : public WEX::TestClass<ContentDialogClosingDeferralIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ContentDialogClosingDeferralIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyClosingDeferralsHoldCloseUntilAllComplete)
            TEST_METHOD_PROPERTY(L"Description", L"A dialog whose Closing handler takes two deferrals stays open until both are completed and then closes with the Closing result; the Closing event args report their runtime class and interfaces.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCancelSetBeforeDeferralCompletesKeepsDialogOpen)
            TEST_METHOD_PROPERTY(L"Description", L"Setting Cancel on deferred Closing event args after the handler returned but before the deferral completes keeps the dialog open; the next Hide without cancel closes it.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
