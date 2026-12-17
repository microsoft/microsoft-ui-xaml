// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    class XamlIslandRootHostingIntegrationTests : public WEX::TestClass<XamlIslandRootHostingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlIslandRootHostingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyGetIslandFromElementResolvesOwningIsland)
            TEST_METHOD_PROPERTY(L"Description", L"XamlIslandRoot.GetIslandFromElement returns the island that hosts an element (host island, a second DesktopWindowXamlSource island, an owner-less application island), null for a detached element and rejects null; an owned island needs its owner; the class reports its runtime class name and queryable interfaces.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyScreenOffsetOverrideMovesIslandScreenOrigin)
            TEST_METHOD_PROPERTY(L"Description", L"XamlIslandRoot.SetScreenOffsetOverride replaces the island's screen origin (rounded to whole pixels) for monitor-bounds queries and windowed popup placement, a later override replaces the earlier one, and other islands keep their origin.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyXamlRootAssociationRejectsSecondIsland)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout or popup associated with one island cannot be associated with or shown in another island; the rejected request changes nothing and the original association keeps working.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WindowedPopupInAppBridgedXamlIslandGetsPopupSiteBridgeWindow)
            TEST_METHOD_PROPERTY(L"Description", L"An unconstrained Popup inside a XamlIsland that the app connected to its own DesktopChildSiteBridge opens in its own visible window placed relative to the island's screen origin, follows offset and host moves, and hides when closed.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InjectedBackPressDismissesRegisteredLightDismissPopup)
            TEST_METHOD_PROPERTY(L"Description", L"An open light-dismiss Popup registered as a back-button listener handles an injected back press by closing, and once closed it no longer handles back presses.")
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
        END_TEST_METHOD()
    };

} } } } } }