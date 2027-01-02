// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    // Each method starts and shuts Xaml down on a UI thread of its own, which only this hosting mode allows; TestServices
    // is not available here. Each method gets its own host process: shutting Xaml down releases the process's
    // Application, and a timed-out UI thread would keep its WindowsXamlManager and DispatcherQueue.
    class WindowsXamlManagerShutdownIntegrationTests : public WEX::TestClass<WindowsXamlManagerShutdownIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(WindowsXamlManagerShutdownIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"Win32Explicit")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(LegacyModelQueueShutdownClosesOpenManagers)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that in the legacy (Version1) shutdown model each InitializeForCurrentThread returns a separate manager, none is the thread's current manager, the Application launches once, and shutting the DispatcherQueue down with two managers still open closes both and shuts Xaml down before ShutdownQueue returns, without raising XamlShutdownCompletedOnThread; later Close calls succeed as no-ops.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LegacyModelReinitializeCancelsPendingClose)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that in the legacy (Version1) shutdown model closing the last manager shuts Xaml down asynchronously, that a new manager initialized before that work runs cancels it (Xaml stays usable with the same Application, which is not launched again), and that closing the new manager then shuts Xaml down.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RemovedShutdownCompletedHandlerIsNotRaised)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a XamlShutdownCompletedOnThread handler removed before the DispatcherQueue shuts down is not called while a still-registered handler is called once with the manager as sender after the thread's manager is gone, and that the manager reports its runtime class name and public interfaces, each of which it answers.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlRootKeptPastXamlShutdownReportsDefaults)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a XamlRoot kept while Xaml shuts down with the thread's DispatcherQueue reports default values when it is read on that thread afterwards.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OpenToolTipReleasedOffThreadAfterXamlShutdown)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a ToolTip that's open when its window closes and Xaml shuts down on the window's thread can be released on another thread.")
        END_TEST_METHOD()
    };

} } } } } }