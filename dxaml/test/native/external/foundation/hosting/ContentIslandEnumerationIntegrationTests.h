// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    // The content-island test hooks need a DesktopWindowXamlSource that the test owns (IslandHelper), which only this
    // hosting mode provides; TestServices is not available here. Each method gets its own host process because it owns
    // a UI thread with a WindowsXamlManager that would outlive a timed-out method.
    class ContentIslandEnumerationIntegrationTests : public WEX::TestClass<ContentIslandEnumerationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ContentIslandEnumerationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"Win32Explicit")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(OpenWindowedPopupsAddContentIslands)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a DesktopWindowXamlSource's content islands are its own island first plus one island per open windowed popup, at least the popup child's size and resized with it; an open non-windowed popup adds none, and closing the windowed popup removes its island, except while an implicit hide animation keeps the closed popup visible.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IslandAndBridgeResolveToHostingWindows)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that elements resolve to the DesktopWindowXamlSource's island and SiteBridge, a windowed popup's content resolves to the popup's own island and the bridge of a visible top-level window sized like that island, hidden once the popup closes (or to the main island and bridge when popups are not followed), non-windowed popup content resolves to the main island, and a detached element resolves to nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlIslandWindowedPopupResolvesToDesktopPopupBridge)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that content of a windowed popup in a XamlIsland (which has no desktop child bridge) resolves to the popup's own island and a DesktopPopupSiteBridge whose visible top-level window is sized like that island.")
        END_TEST_METHOD()

    private:
        ATOM m_windowClassAtom = 0;
    };

} } } } } }