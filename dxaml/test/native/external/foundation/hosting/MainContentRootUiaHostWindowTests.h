// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

//
// Tests for the UI Automation host window of Xaml's main (non-island) content root. Once created, that window lives
// until Xaml shuts down on its thread, so the test runs on its own UI thread like XamlIslandTests: it creates a
// DispatcherQueueController, initializes Xaml with WindowsXamlManager, and shuts Xaml down on that thread before it
// exits. TestServices is not available in this hosting mode.
//
class MainContentRootUiaHostWindowTests : public WEX::TestClass<MainContentRootUiaHostWindowTests>
{
public:
    BEGIN_TEST_CLASS(MainContentRootUiaHostWindowTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        // Even though we're not a UAP, this is needed to load an AppxManifest and Xaml types.
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        // When running this test, make sure to run with -hostingMode set to "Win32Explicit"
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"Win32Explicit")
    END_TEST_CLASS()

    TEST_METHOD_SETUP(TestSetup)

    BEGIN_TEST_METHOD(MainWindowUiaHostProviderLifecycleOnDedicatedThread)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies that automation peers have no UIA provider until the main UIA host window exists, that the host window is created once for the given hwnd as a Window provider and then serves element providers, that mock UIA listeners are reported only after they are enabled, and that the host window provider reports the element as unavailable after Xaml shuts down.")
    END_TEST_METHOD()
};

} } } } } }
