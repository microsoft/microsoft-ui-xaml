// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Stowed {

    class ErrorContextCoverageIntegrationTests : public WEX::TestClass<ErrorContextCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ErrorContextCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            // Warning/error contexts, the fail-fast mock, DebugSettings and environment variables are process-wide.
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyLayoutCycleWarningContextsAreStowedOnFailFast)
            TEST_METHOD_PROPERTY(L"Description", L"A real layout cycle records bounded warning contexts that are stowed (as non-error entries) with the error contexts at a fail-fast; a later layout that settles inside the warning window discards them.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyErrorContextLogFileWrittenOnThreadDeinit)
            TEST_METHOD_PROPERTY(L"Description", L"On debug (DBG) builds, with ErrorContextLogFile and ErrorContextLogOnShutdown set, deinitializing a thread's error contexts appends the loaded modules and the error stacks to the log file; incomplete settings, and free builds, write nothing.")
        END_TEST_METHOD()
    };

}}}}}}
