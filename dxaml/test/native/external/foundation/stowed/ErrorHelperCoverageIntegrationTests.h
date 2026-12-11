// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Stowed {

    class ErrorHelperCoverageIntegrationTests : public WEX::TestClass<ErrorHelperCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ErrorHelperCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            // The WinRT error reporting flags are process-wide.
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ApiCalledOnAnotherThreadFailsWithWrongThread)
            TEST_METHOD_PROPERTY(L"Description", L"Using a Xaml object from a thread that has no Xaml core fails with RPC_E_WRONG_THREAD, and the object stays usable on its own thread.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReportedErrorKeepsItsMessageWhenWinRtErrorInfoIsSuppressed)
            TEST_METHOD_PROPERTY(L"Description", L"A failing Xaml API call leaves an IErrorInfo with a description on the thread, also when the WinRT error reporting flags suppress SetErrorInfo, and the flags are restored afterwards.")
        END_TEST_METHOD()
    };

}}}}}}
