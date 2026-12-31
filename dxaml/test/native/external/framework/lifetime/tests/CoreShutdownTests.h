// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <wex.common.h>
#include <wextestclass.h>
#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Lifetime {

    class CoreShutdownTests
    {
    public:
        BEGIN_TEST_CLASS(CoreShutdownTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")

            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"f62323d4-fd46-4c98-aa85-334db95ba8f6;27f34780-4ef6-4102-929f-29737dfda1b9;0a9cdf5f-1e1b-4b1d-9659-b354bf5f4ca6")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)

        TEST_METHOD_CLEANUP(TestCleanup)
        
        BEGIN_TEST_METHOD(RoutedEventArgsCleanup)
            TEST_METHOD_PROPERTY(L"Description", L"Properly clean up outstanding RoutedEventArgs peers that could outlive the core.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FocusedTextBoxAtCoreShutdown)
            TEST_METHOD_PROPERTY(L"Description", L"Tear down the core with a focused TextBox still in the tree without faulting in input services.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OffThreadReleaseBeforeIslandCreation)
            TEST_METHOD_PROPERTY(L"Description", L"Queued releases must not leave frame-dependent work pending before a WPF host creates a XAML island.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OffThreadReleaseWakesIdleCleanup)
            TEST_METHOD_PROPERTY(L"Description", L"Release native resources on an idle UI thread without requesting rendering or manual cleanup.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageOffThreadReleaseAfterCoreShutdown)
            TEST_METHOD_PROPERTY(L"Description", L"Releasing a Page off-thread after XAML core shutdown must not dereference a null DXamlCore in Page::~Page.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CleanupTipCompletesAcrossTicks)
            TEST_METHOD_PROPERTY(L"Description", L"A cleanup that spans ticks and gains a later arrival runs one cleanup TiP sample until the queue drains.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DisconnectedDependencyObjectHasNoDispatcher)
            TEST_METHOD_PROPERTY(L"Description", L"A live Grid reports the UI thread's DispatcherQueue; after XAML shuts down while the test still holds the Grid, reading its Dispatcher and DispatcherQueue from the test thread succeeds and returns null for both, and the Grid is released off the UI thread.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlRootReleasedOffThreadAfterCoreShutdown)
            TEST_METHOD_PROPERTY(L"Description", L"The test keeps the window's XamlRoot while XAML shuts down, then releases it on the test thread without tearing down the content root off its UI thread.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectorReleasedOffThreadAfterCoreShutdown)
            TEST_METHOD_PROPERTY(L"Description", L"The test keeps a ListView while XAML shuts down, then releases it on the test thread, so the Selector is destroyed off its UI thread.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TrackerHandlesWorkOffThreadAfterCoreShutdown)
            TEST_METHOD_PROPERTY(L"Description", L"A Grid's tracker handle rejects the test thread while XAML runs; after XAML shuts down while the test still holds the Grid, the test thread can read, set, create and delete the Grid's tracker handles.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EventSourceRevokeDuringPeerTeardown)
            TEST_METHOD_PROPERTY(L"Description", L"Revoking the last ActualThemeChanged or routed event handler during peer teardown unregisters once and blocks post-teardown re-registration.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EventSourceResubscribeAfterRemovingLastHandlerDeliversEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Removing the last ActualThemeChanged or routed event handler and subscribing again on a live peer still delivers events.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP")
        END_TEST_METHOD()
    };
} } } } } }
