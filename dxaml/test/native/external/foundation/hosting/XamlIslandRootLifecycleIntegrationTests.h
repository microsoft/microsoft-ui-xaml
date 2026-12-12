// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    class XamlIslandRootLifecycleIntegrationTests : public WEX::TestClass<XamlIslandRootLifecycleIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlIslandRootLifecycleIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyHostedIslandSurvivesSiteLinkDisconnect)
            TEST_METHOD_PROPERTY(L"Description", L"Closing the ChildSiteLink that hosts a XamlIsland, while the island stays alive, disconnects the island's ContentIsland (IsConnected false, Disconnected raised once, no new Connected) and resets only that island's last-input-device state to None (the main window root keeps its own), while the island keeps its ContentIsland, content and XamlRoot.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRtlBridgeOverrideIsForcedBackToLtr)
            TEST_METHOD_PROPERTY(L"Description", L"When an app mirrors a DesktopWindowXamlSource bridge (LayoutDirectionOverride = RightToLeft), the island reports RTL while XAML still computes its screen origin as the bridge window's top-left corner; on the next ContentIsland state change XAML forces the bridge back to LeftToRight (override value, WS_EX_LAYOUTRTL cleared, island direction LTR) with the content FlowDirection and screen origin unchanged.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyIslandFocusLossWithFocusedPanelClosesLightDismissPopup)
            TEST_METHOD_PROPERTY(L"Description", L"With a plain custom Panel focused inside an open light-dismiss Popup, moving Win32 focus from the XAML island to another window of the host closes the popup (Closed raised once): the hosted-component-HWND focus exception for Panel elements does not apply to an ordinary Panel. Focusing the panel alone keeps the popup open.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEnvironmentThemeChangeReevaluatesApplicationTheme)
            TEST_METHOD_PROPERTY(L"Description", L"With the system app theme read through a RegGetValueW detour, WM_THEMECHANGED on the host window (reported by the ContentIslandEnvironment as ThemeChanged) makes XAML re-evaluate the system theme: nothing changes while the theme is unchanged or before the notification, then Application.RequestedTheme follows light and back to dark with exactly one ActualThemeChanged per switch.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRtlHostCaptionPointerReachesElementUnderPointer)
            TEST_METHOD_PROPERTY(L"Description", L"In a right-to-left app window with a caption non-client region over the island, a mouse move over the left part of the caption reaches the XAML element under the pointer at the pointer's position, not the element at the mirrored position.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()
    };

} } } } } }