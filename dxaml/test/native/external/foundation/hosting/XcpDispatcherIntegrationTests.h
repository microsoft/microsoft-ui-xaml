// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    class XcpDispatcherIntegrationTests : public WEX::TestClass<XcpDispatcherIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XcpDispatcherIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyLayoutAndPaintStayLiveWithDispatcherReentrancyChecks)
            TEST_METHOD_PROPERTY(L"Description", L"With the dispatcher reentrancy checks enabled (plain, then allow-paused), an injected WM_PAINT and resizes keep layout live with exact SizeChanged sizes; a dispatch pause requested at the end of a tick holds the next layout until the test resumes it.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDispatchPauseRequestedInRenderedHandlerEndsWithHandler)
            TEST_METHOD_PROPERTY(L"Description", L"An unbalanced IUIElementPrivate.PauseNewDispatchIfAvailable inside CompositionTarget.Rendered does not hold layout after the handler returns, a balanced pause/resume keeps layout live, and a pause request outside Rendered does not stop later layout; each step's SizeChanged at the new width arrives within 10 s.")
                        TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CoreShutdownWithPendingReentrancyCheckIsSafe)
            TEST_METHOD_PROPERTY(L"Description", L"With reentrancy checks on, a dedicated island thread resizes its content and shuts its DispatcherQueue down in the same turn; Unloaded has been raised exactly once when ShutdownQueue returns and never again, the thread exits cleanly, and a second island thread loads again.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()
    };

} } } } } }
