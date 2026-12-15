// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace AppBar {

    class ApplicationBarServiceCoverageIntegrationTests : public WEX::TestClass<ApplicationBarServiceCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ApplicationBarServiceCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyShiftTabOrderAcrossPageAppBarsAndContent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Shift+Tab cycles only through open light-dismiss Page AppBars (bottom bar from its last element, then top bar), and that with sticky, visible-when-closed bars it goes top bar, bottom bar, then page content, with both bars staying open.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTabWrapsWithinLoneTopAppBarUntilSticky)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that removing the BottomAppBar takes it out of the tree and out of the right-click toggle, that Tab/Shift+Tab wrap inside the remaining light-dismiss TopAppBar, and that a sticky TopAppBar lets Shift+Tab leave to the page's last element, and that both bars are destroyed once the page and the bars are released.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTabWrapsWithinLoneBottomAppBarUntilSticky)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Tab/Shift+Tab wrap inside a lone light-dismiss BottomAppBar, and that a sticky BottomAppBar lets Tab leave to the page's first element, Shift+Tab from there re-enter the bar at its last element and Shift+Tab from the bar's first element leave to the page's last element, with the bar staying open.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyWindowDeactivationClosesOnlyNonStickyPageAppBars)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that deactivating a Window whose Page has open AppBars closes only the non-sticky bar and, because that bar had focus, returns focus programmatically (reported as Pointer while Mouse is the recorded last input device) to the page element focused before it opened, and that activating the Window closes nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRightClickToggleLeavesPageCommandBarUnchanged)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that right-clicking page content toggles the Page's AppBar but never opens or closes the Page's CommandBar.")
        END_TEST_METHOD()
    };

} } } } } }
