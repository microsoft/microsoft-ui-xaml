// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

//
// Tests for the per-thread Xaml core services that hosting relies on: popup monitor bounds for a
// DesktopWindowXamlSource (work area opt-out and the simulated input pane), the theme-change notification,
// failing LayoutUpdated handlers, the thread checks for activation and property access, and the UIA provider
// of an automation peer before any UIA client has asked for it. All of them use the TestServices UI thread.
//
class XamlCoreHostingCoverageTests : public WEX::TestClass<XamlCoreHostingCoverageTests>
{
public:
    BEGIN_TEST_CLASS(XamlCoreHostingCoverageTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(AvailableMonitorRectHonorsWorkAreaOptOutAndSimulatedInputPane)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that the available monitor rect of a DesktopWindowXamlSource element is the monitor work area by default and the whole monitor after ShouldConstrainPopupsToWorkArea is cleared, in client DIPs, with the island's screen offset and the target point in physical pixels, and that a simulated input pane is reported and shortens the rect only by the part of it that overlaps the monitor area.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(SimulatedThemeChangeRestoresSystemFontScale)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that a simulated system theme change re-reads the system text scale factor, replacing a font scale override that differs from it, while the theme resources of an unchanged theme keep resolving to the same color.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(FailingLayoutUpdatedHandlerDoesNotStopLayout)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that an exception from a LayoutUpdated handler does not stop layout: the layout pass that raised it is still applied and later layout passes keep raising LayoutUpdated for other elements. Any report of the failure through Application.UnhandledException (host-dependent) is at most one and carries the handler's HRESULT.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(FailingLayoutUpdatedHandlerReportsUnhandledError)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that an exception from a LayoutUpdated handler is reported exactly once through Application.UnhandledException with the handler's HRESULT, in a host process of its own, and that the layout pass that raised the event is still applied.")
        TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(OffThreadActivationAndPropertyAccessReportWrongThread)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that activating Xaml types and reading or writing a dependency property from a thread without a Xaml core fail with RPC_E_WRONG_THREAD and leave the element unchanged, also while core shutdown is enabled (a thread without a core is not an idle core), while the same calls succeed on the UI thread.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(AutomationPeerRawProviderQueryBeforeUiaClient)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that, while no UIA client has asked the Xaml core's window for its provider (so the core has no UIA host window), querying an automation peer for IRawElementProviderFragment fails with E_NOINTERFACE and returns no provider, repeatably, and leaves the peer usable.")
    END_TEST_METHOD()
};

} } } } } }
