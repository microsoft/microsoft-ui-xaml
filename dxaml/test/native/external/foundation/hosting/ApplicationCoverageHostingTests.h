// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

//
// Tests for an app-derived Application, which only a test that starts Xaml itself can create: the WPF test host
// already owns the process's Application. Like XamlIslandTests, each test spins up its own UI thread with a
// DispatcherQueueController, creates the derived Application there, initializes Xaml with WindowsXamlManager, and tears
// everything down on that thread before it exits. TestServices is not available in this hosting mode.
//
class ApplicationCoverageHostingTests : public WEX::TestClass<ApplicationCoverageHostingTests>
{
public:
    BEGIN_TEST_CLASS(ApplicationCoverageHostingTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        // Even though we're not a UAP, this is needed to load an AppxManifest and Xaml types.
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        // When running this test, make sure to run with -hostingMode set to "Win32Explicit"
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"Win32Explicit")
        // Each method runs in a host process of its own. If a method's UI thread does not finish within the wait, it
        // still owns its Application, WindowsXamlManager and DispatcherQueue, and a later method in the same process
        // would fail its "no Application" precondition. The exact UnhandledException report count of the OnLaunched
        // failure method also needs a fresh process, because whether a wrapped-delegate error reaches
        // Application.UnhandledException can depend on what ran earlier in the process.
        TEST_CLASS_PROPERTY(L"IsolationLevel", L"Method")
    END_TEST_CLASS()

    TEST_METHOD_SETUP(TestSetup)

    BEGIN_TEST_METHOD(DerivedApplicationReceivesEachTypedActivationThroughOverrides)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that a derived Application receives each FrameworkView activation in exactly the override that matches its kind, with the activation args, and that the activation succeeds and releases the args.")
        TEST_METHOD_PROPERTY(L"BVT", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(DerivedApplicationResourceManagerRequestedAndPreCorePointerMode)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that RequiresPointerMode can be set on a new Application before Xaml starts and is rejected with E_NOT_SUPPORTED, unchanged, after Xaml started, and that Xaml startup raises ResourceManagerRequested once from the Application with args that have no custom ResourceManager, only to handlers that are still registered.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(DerivedApplicationFirstLaunchReceivesPlainLaunchArguments)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that the OnLaunched call that Xaml startup raises passes UWP launch args of kind Launch that report NotRunning, no splash screen, tile id or arguments, are both IActivatedEventArgs and ILaunchActivatedEventArgs, and are not file activation args.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(DerivedApplicationOnLaunchedFailureRaisesUnhandledException)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that a Launch activation returns the failure of a throwing OnLaunched override and reports it once, as that error, through Application.UnhandledException, and that a later Launch activation succeeds without a report.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(StaticFocusHandlersRemovedDuringXamlShutdown)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that the FocusManager static GotFocus handler is kept until Xaml shuts down and is released on the Xaml thread during the shutdown, and that removing the GotFocus, LostFocus, GettingFocus, LosingFocus and FocusedElementRemoved static handlers from that release succeeds.")
    END_TEST_METHOD()
};

} } } } } }
