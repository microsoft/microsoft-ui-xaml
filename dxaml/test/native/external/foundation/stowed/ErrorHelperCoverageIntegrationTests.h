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

        BEGIN_TEST_METHOD(FailingLoadedHandlerIsReportedAsUnhandledExceptionWithPublicErrorCode)
            TEST_METHOD_PROPERTY(L"Description", L"A Loaded handler that fails with a bare HRESULT (no error info) raises Application.UnhandledException once per failure: internal Xaml layout-cycle and UI Automation codes are reported as their public HRESULTs with a message, and an HRESULT without system text keeps its value and gets the 'text not found' system message; a handler that returns the failure of a Xaml API call it made (an invalid ManipulationMode) gets Xaml's own message for that failure instead of the system text.")
            // Unhandled errors are process-wide state; the method runs in its own process.
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnhandledErrorReportedOnAThreadWithoutXamlRaisesHandledUnhandledException)
            TEST_METHOD_PROPERTY(L"Description", L"An unhandled error that app code reports with RoReportUnhandledError on a thread without Xaml raises Application.UnhandledException on that thread with the reported HRESULT and message; when the handler marks it handled the process keeps running and Xaml stays usable.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FailingUnhandledExceptionHandlerOnAThreadWithoutXamlIsReportedAgain)
            TEST_METHOD_PROPERTY(L"Description", L"When an Application.UnhandledException handler running on a thread without Xaml marks the error handled but itself fails with an internal Xaml layout-cycle code, Xaml reports that failure as a new unhandled error on the same thread: the handler is raised again with the public E_LAYOUTCYCLE HRESULT and a message, and once that is handled the process keeps running.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()
    };

}}}}}}
