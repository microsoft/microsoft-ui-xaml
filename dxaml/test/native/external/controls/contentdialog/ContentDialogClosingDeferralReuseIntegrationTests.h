// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ContentDialog {

    // ContentDialogClosingDeferral object identity and reuse after completion.
    class ContentDialogClosingDeferralReuseIntegrationTests : public WEX::TestClass<ContentDialogClosingDeferralReuseIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ContentDialogClosingDeferralReuseIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyCompletedClosingDeferralRejectsSecondComplete)
            TEST_METHOD_PROPERTY(L"Description", L"A closing deferral reports its runtime class and interfaces; completing it closes the dialog, completing it again fails and changes nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyButtonClickDeferralSurvivesAnotherDialogClosing)
            TEST_METHOD_PROPERTY(L"Description", L"A button-click deferral taken by one dialog can still be completed after a different dialog has closed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLateClosingDeferralAfterDialogClosedAnotherWayIsNoOp)
            TEST_METHOD_PROPERTY(L"Description", L"An in-place dialog that finishes closing by another path while its Closing deferral is pending is not affected when that deferral is completed later.")
        END_TEST_METHOD()
    };

} } } } } }