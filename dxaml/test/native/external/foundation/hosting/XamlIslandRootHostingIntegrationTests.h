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

        BEGIN_TEST_METHOD(ClosedFlyoutOpensInSecondWindowAndBackInFirst)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout that was open in one window and is closed opens in a second window, and then in the first one again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FlyoutOpensInSecondWindowRightAfterHide)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout that is shown in a second window right after Hide() closes in the first window and then opens in the second one.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NestedFlyoutReopensTopLevelInSameAndSecondWindow)
            TEST_METHOD_PROPERTY(L"Description", L"A child flyout opened inside a parent flyout reopens top-level in the same window without dismissing its parent, and moves cleanly to a second window right after Hide().")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SharedFlyoutsOpenInBothWindows)
            TEST_METHOD_PROPERTY(L"Description", L"One flyout that is set as Button.Flyout or as ContextFlyout in two windows opens in both, whichever comes first.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContextFlyoutOpensInWindowThatItsElementMovedTo)
            TEST_METHOD_PROPERTY(L"Description", L"The ContextFlyout of an element that moves from one window to another opens in the new window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SubMenuOpensInWindowOfItsMenu)
            TEST_METHOD_PROPERTY(L"Description", L"When a MenuFlyout is shown in a second window, its sub menu opens there too.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MenuOpensAtRequestedPointOfSecondWindow)
            TEST_METHOD_PROPERTY(L"Description", L"A MenuFlyout that was open in one window opens at the same point of a second window as a new MenuFlyout.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OpenFlyoutStaysInItsWindow)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout that is open, also after a canceled closing, cannot be shown in a second window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FlyoutStaysInWindowThatAppChose)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout whose XamlRoot was set by the app, before or after it was shown, cannot be shown in another window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FlyoutOpensInOtherWindowsAfterWindowThatAppChoseCloses)
            TEST_METHOD_PROPERTY(L"Description", L"When the window that the app set as the XamlRoot of a flyout is closed, the flyout opens in one other window after the other.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SubMenuWithHideAnimationOpensInWindowOfItsMenu)
            TEST_METHOD_PROPERTY(L"Description", L"A sub menu with an implicit hide animation opens in the window of its menu, both while the animation still plays in the other window and after it ended.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RemovedTargetLeavesFlyoutInItsWindow)
            TEST_METHOD_PROPERTY(L"Description", L"Showing a closed flyout at an element that was removed from a second window fails, and the flyout stays in the first window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FlyoutWithInvalidPositionStaysInItsWindow)
            TEST_METHOD_PROPERTY(L"Description", L"Showing a closed flyout at an invalid position of a second window fails, and the flyout stays in the first window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TransientFlyoutPassesInputToItsWindow)
            TEST_METHOD_PROPERTY(L"Description", L"A transient flyout that opens in one window after the other passes the input outside of it to the window that it is shown in, whether Hide() or a light dismiss closed it before.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PointerMoveAwayClosesFlyoutInItsNewWindow)
            TEST_METHOD_PROPERTY(L"Description", L"A flyout that closes when the pointer moves away does so in its new window too, after a light dismiss in a window that is still open or already closed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CommandBarFlyoutBackdropFollowsItsWindow)
            TEST_METHOD_PROPERTY(L"Description", L"The SystemBackdrop of a CommandBarFlyoutCommandBar connects to the XamlRoot of the window that the flyout is shown in, and doesn't connect again in the same window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OverflowButtonMenuPassesInputToItsWindow)
            TEST_METHOD_PROPERTY(L"Description", L"One menu that is set on overflow buttons of command bars in two windows passes the input outside of it to the window that it is shown in.")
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