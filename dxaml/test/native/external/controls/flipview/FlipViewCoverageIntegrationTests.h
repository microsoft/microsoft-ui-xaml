// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace FlipView {

    // FlipView automation peers, navigation buttons, wheel/focus input and item-collection changes.
    class FlipViewCoverageIntegrationTests : public WEX::TestClass<FlipViewCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(FlipViewCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(FlipViewPeerChildrenAreNavigationButtonsThenSelectedItem)
            TEST_METHOD_PROPERTY(L"Description", L"The peer created for a horizontal FlipView is a FlipViewAutomationPeer (class FlipView, control type FlipView) whose only child is the selected item's data peer while the navigation buttons are hidden; while hovering, the shown horizontal previous/next button peers come first; the data peer follows SelectedIndex.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerticalFlipViewPeerUsesVerticalNavigationButtons)
            TEST_METHOD_PROPERTY(L"Description", L"For a FlipView whose items panel stacks vertically, the peer has only the data child while the buttons are hidden, and the shown vertical (not horizontal) previous/next buttons as button children while hovering.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FlipViewPeerWithoutSelectedItemHasNoChildren)
            TEST_METHOD_PROPERTY(L"Description", L"An empty FlipView peer has an empty (non-null) children collection; after a single item is added the peer reports only that item's data peer (a single item shows no navigation buttons).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FlipViewItemPeerReportsFlipViewItemClassAndListItemType)
            TEST_METHOD_PROPERTY(L"Description", L"A FlipViewItem creates a FlipViewItemAutomationPeer (class FlipViewItem, control type ListItem) owned by the container; the peer can also be constructed explicitly, rejects a null owner and answers QueryInterface for every IID it reports; its runtime class and activation factory do too.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedFlipViewPeersComposeInnerPeer)
            TEST_METHOD_PROPERTY(L"Description", L"Classes derived from FlipViewAutomationPeer and FlipViewItemAutomationPeer keep the base control types and children while an overridden class name wins.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MouseWheelDownOnLastItemKeepsSelection)
            TEST_METHOD_PROPERTY(L"Description", L"Wheeling down on the last item (or on a single-item FlipView) neither changes the selection nor raises SelectionChanged, while wheeling up moves to the previous item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RemovingItemBeforeSelectionShiftsSelectedIndex)
            TEST_METHOD_PROPERTY(L"Description", L"Removing an item before the selected one keeps the same selected item at the decremented index; removing a later item keeps the index; removing the selected last item selects the new last item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReplacingSelectedSourceItemKeepsSelectedIndex)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing the selected item in an observable ItemsSource keeps SelectedIndex and selects the replacement; replacing another item leaves the selection unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NavigationButtonsHideAfterShowDuration)
            TEST_METHOD_PROPERTY(L"Description", L"Moving the mouse over a FlipView shows the previous/next buttons; they are still shown after about one second and collapse once the three second show duration elapses without further input.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FocusingTabStopFlipViewForwardsFocusToItem)
            TEST_METHOD_PROPERTY(L"Description", L"When a tab-stop FlipView itself receives keyboard focus, focus is forwarded to one of its FlipViewItem containers.")
        END_TEST_METHOD()
    };

} } } } } }
