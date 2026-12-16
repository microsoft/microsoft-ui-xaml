// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SemanticZoom {

    // SemanticZoom view changes driven by Ctrl+mouse wheel over grouped ListViews, group-header Enter, the zoom-out
    // button, the back button, the SemanticZoom automation peer and re-templating.
    class SemanticZoomViewChangeIntegrationTests : public WEX::TestClass<SemanticZoomViewChangeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SemanticZoomViewChangeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(CtrlWheelOverFirstItemOfVariableSizedWrapGridGroupReportsItem)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+wheel over the first of three non-square items in a VariableSizedWrapGrid group panel zooms out with that item as source (with its container bounds) and its group as destination.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlWheelOverLegacyGroupedListMiddleItemReportsItemAndGroup)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+wheel over the middle item of a group in a grouped ListView with StackPanel items and group panels zooms out with that item as source and its group as destination.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlWheelOverLegacyGroupedListLastItemOfGroupReportsItemAndGroup)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+wheel over the last item of a group (next to the following group's header) in a legacy grouped ListView zooms out with that item as source and its group as destination.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlWheelOverVariableSizedWrapGridGroupItemReportsItem)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+wheel over an item inside a VariableSizedWrapGrid group panel (no item lookup) zooms out reporting that item as source and its group as destination.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlWheelOverEmptyGroupHeaderReportsGroup)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+wheel over the header of an empty group in a legacy grouped ListView zooms out reporting that group as source and destination.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderEnterZoomsOutFromFirstItemAndItemEnterZoomsBackToGroup)
            TEST_METHOD_PROPERTY(L"Description", L"Enter on a group header zooms out with the first item at or after that group as source; Enter on a zoomed-out group zooms in with the group as destination, focusing the first item of the nearest earlier non-empty group when it is empty; the inactive view's peer is offscreen.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ZoomInToTrailingEmptyGroupFocusesFirstItemOfFirstGroup)
            TEST_METHOD_PROPERTY(L"Description", L"With a1 focused before zooming out, zooming in to the last of two trailing empty groups searches back to the first group and focuses its first item (a0), not the previously focused a1.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ResizeParentsAReplacedViewPeerToTheSemanticZoomPeer)
            TEST_METHOD_PROPERTY(L"Description", L"After a resize, the automation peers of both views, including a zoomed-out view assigned after the SemanticZoom peer was created, have the SemanticZoom peer as parent.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(AutomationPeerTogglePatternSwitchesViews)
            TEST_METHOD_PROPERTY(L"Description", L"SemanticZoomAutomationPeer exposes the Toggle pattern: ToggleState follows IsZoomedInViewActive, Toggle switches views unless CanChangeViews is false, and fails when the control is disabled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UiaClientIsNotifiedWhenToggleStateChanges)
            TEST_METHOD_PROPERTY(L"Description", L"A UI Automation client listening for ToggleState property changes on a SemanticZoom is notified each time the Toggle pattern switches views, and reads the new ToggleState.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(AutomationChildrenFollowActiveView)
            TEST_METHOD_PROPERTY(L"Description", L"The peer's children are the active view's peer, before and after a view change and a resize; a SemanticZoom without a template has no children.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MouseMoveShowsZoomOutButtonAndClickZoomsOut)
            TEST_METHOD_PROPERTY(L"Description", L"With IsZoomOutButtonEnabled, mouse movement over the zoomed-in view shows the zoom-out button, which hides itself again; clicking it zooms out. Without IsZoomOutButtonEnabled the button stays hidden.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BackButtonCancelsJumpListWithoutSourceItem)
            TEST_METHOD_PROPERTY(L"Description", L"A back-button press while zoomed out is handled and zooms back in without a source item, unlike a regular toggle from the zoomed-out view.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RetemplatedSemanticZoomStillTogglesAndIdentifiersMatch)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing a loaded SemanticZoom's template keeps view toggling working with the new presenters, and the static DependencyProperty identifiers address the typed properties.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ZoomInToViewWithOnlyEmptyGroupsCompletes)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming in with Enter from a group tile into a grouped ListView whose groups are all empty (no item can take focus) completes the view change and activates the zoomed-in view.")
        END_TEST_METHOD()

                    BEGIN_TEST_METHOD(ZoomInToViewWithEmptyListCompletes)
                        TEST_METHOD_PROPERTY(L"Description", L"Zooming in with Enter from a tile of the zoomed-out view into an ungrouped zoomed-in ListView that has no items completes the view change and activates the zoomed-in view.")
                    END_TEST_METHOD()
    };

} } } } } }
