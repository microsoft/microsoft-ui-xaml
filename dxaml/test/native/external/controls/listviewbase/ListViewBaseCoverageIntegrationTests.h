// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBase {

    // ListViewBase API surface, selection gestures, persistence and automation-peer behaviors.
    class ListViewBaseCoverageIntegrationTests : public WEX::TestClass<ListViewBaseCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ListViewBaseCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(RelativeScrollPositionDistinguishesHeaderFooterGroupHeaderAndKeylessItem)
            TEST_METHOD_PROPERTY(L"Description", L"ListViewPersistenceHelper.GetRelativeScrollPosition serializes a visible Header or Footer without asking for a key, a first visible group header through its group, an item without a key as a no-op position, a header position restores the list start, a footer position restores the end, and a group-header position restores that group to the top.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RelativeScrollPositionRejectsLegacyPanelAndUnloadedList)
            TEST_METHOD_PROPERTY(L"Description", L"GetRelativeScrollPosition fails with E_FAIL for a StackPanel items panel and with E_INVALIDARG before the items panel exists.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TypedPropertiesMatchDependencyPropertyIdentifiers)
            TEST_METHOD_PROPERTY(L"Description", L"Every ListViewBase typed property reads and writes the value of its static DependencyProperty identifier, with the documented defaults.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedListViewBaseAndRetemplatedListViewKeepScrolling)
            TEST_METHOD_PROPERTY(L"Description", L"A class derived from ListViewBase is composable and reports its own runtime class name; replacing a loaded ListView's template rebinds ScrollIntoView to the new ScrollViewer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DisplayMemberPathWithItemTemplateHasHelpfulError)
            TEST_METHOD_PROPERTY(L"Description", L"A ListView with DisplayMemberPath and an ItemTemplate or ItemTemplateSelector fails to prepare a container with E_UNEXPECTED and a message that names these properties. After DisplayMemberPath or both template properties are cleared, it prepares the container.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContainerUpdateBudgetAndConnectedAnimationValidation)
            TEST_METHOD_PROPERTY(L"Description", L"With a SetDesiredContainerUpdateDuration budget every container-content phase is still delivered (bounded wait), and PrepareConnectedAnimation rejects an unknown element name.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ListViewBaseAutomationPeerCanBeConstructedAndDerived)
            TEST_METHOD_PROPERTY(L"Description", L"ListViewBaseAutomationPeer can be activated for a ListView (also through a derived class that overrides GetClassNameCore) with the List control type, and rejects a null owner.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BackButtonEndsReorderMode)
            TEST_METHOD_PROPERTY(L"Description", L"A back-button press delivered to a ListView in ReorderMode.Enabled is handled and turns ReorderMode off.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ModifierKeysUpdateSelectionInMultipleAndExtendedModes)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+Space toggles, Ctrl+Shift+Space selects or deselects the range from the anchor (by the anchor's state in Multiple mode), arrows move the Multiple-mode anchor and Shift+arrows extend from it, Shift+Space replaces the selection (including items outside the new range) in Extended mode; Space on a legacy-panel item raises ItemClick with the item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectionActiveTracksFocusWithSelectedItems)
            TEST_METHOD_PROPERTY(L"Description", L"IsSelectionActive is false while nothing has focus and becomes true when a tab-stop ListView with selected items receives focus, without changing the selection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RemovingOrReplacingAnchorItemRestartsShiftRangeAtFirstItem)
            TEST_METHOD_PROPERTY(L"Description", L"When the selection anchor item is removed or replaced and nothing stays selected, Shift+Space selects from the first item to the focused item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ControlsPeersAndFactoriesListQueryableInterfaces)
            TEST_METHOD_PROPERTY(L"Description", L"IInspectable.GetIids lists only queryable interfaces on ListView, Hub, SemanticZoom, ScrollBar and GroupStyleSelector instances, on the ListView, Hub, SemanticZoom and ScrollBar automation peers, and on the activation factories of ListViewBase, Hub, SemanticZoom, ScrollBar, GroupStyleSelector and of the ListViewBase, Hub, SemanticZoom and ScrollBar peers; ListView and Hub list ISemanticZoomInformation and the SemanticZoom peer lists IToggleProvider.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SemanticZoomInformationMakeVisibleHonorsBoundsAndWaitsForLoad)
            TEST_METHOD_PROPERTY(L"Description", L"ISemanticZoomInformation.MakeVisible on a loaded horizontal ListView scrolls the item to the X position of the requested bounds; on a ListView that is not loaded yet it scrolls the item to the top once the list is loaded.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GridViewDataItemScrollItemScrollsUnrealizedItemIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"IScrollItemProvider.ScrollIntoView on a GridViewItemDataAutomationPeer for an item outside the viewport scrolls the GridView so the item is realized and visible.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InternalItemsInterfacesAndUnsupportedViewSourceSweep)
            TEST_METHOD_PROPERTY(L"Description", L"Calls on internal items interfaces (an item container's drop offset, the Hub's unsupported generator-host members) and a CollectionViewSource source that is iterable but whose iterator fails return the HRESULTs the product defines.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContainerContentChangingRecycleRegistrationAndLowerPhase)
            TEST_METHOD_PROPERTY(L"Description", L"A callback registered for a container entering the recycle queue does not stall the list while items are removed, and containers that ask for phases 1 or 3, then for a lower phase 2 from phase 3, get exactly those phases; the items panel answers GetInsertionIndexes from a recycle-queue callback while Items.Clear() recycles its containers; after the last item is removed from the first phase-1 callback the remaining five containers get exactly one phase-1 callback each; a ScrollIntoView plus UpdateLayout from a phase-1 callback after a jump succeeds and realizes the target item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(KeyboardAndGamepadNavigationEdgeCases)
            TEST_METHOD_PROPERTY(L"Description", L"A gamepad trigger on an element of a ListView template without an ItemsPresenter keeps focus there and Tab (TabNavigation Local) leaves the ListView; Tab into an empty Local-navigation ListView focuses the Button in its Footer; gamepad Up from a focused item scrolled out of view focuses the first visible item; gamepad Up from the first item focuses a Hyperlink in the ListView Header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UiaDropTargetEffectAndItemPeerRelease)
            TEST_METHOD_PROPERTY(L"Description", L"With a UIA property-changed listener, keyboard reorder (Alt+Shift+Down) moves the item for named and unnamed items, the item's IDragProvider then reports no grabbed items, and a UIA client can walk and release the item peers of a list whose containers are Raw with a focusable child.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PendingScrollIntoViewSuppliesTabStopCandidate)
            TEST_METHOD_PROPERTY(L"Description", L"Moving focus with Tab into a ListView right after ScrollIntoView (same UI tick, list never focused) focuses an item of the list, for ungrouped and grouped ItemsStackPanel lists, and focuses an item or group header when the target is a group; ScrollIntoView of the last item, called once from a ViewChanging handler of a jump that leaves the focused first item outside the new window, succeeds, realizes the last item and keeps the item count.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MouseReorderTracksFocusedItemAndItemChangesDuringDrag)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse reorder of item 0 below item 3 while item 1 is focused moves the item and keeps the other items; an item appended during a drag, and a drag over containers that accept drops, end with a completed drag.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HorizontalReorderDragNearLeftEdgeScrollsBack)
            TEST_METHOD_PROPERTY(L"Description", L"Dragging an item of a scrolled horizontal ListView next to its left edge scrolls the list back (edge scrolling), and dropping ends the drag.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UiaReorderDragHeldOverItemReportsEffectAndGrabbedItems)
            TEST_METHOD_PROPERTY(L"Description", L"While a mouse drag of item 0 is held over item 2 (containers accept drops, no UIA listener), the ListView peer's IDropTargetProvider reports a non-empty drop effect and item 0's IDragProvider reports at most one grabbed item; the drag then completes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupedReorderDragOverHeaderAndGroupPadding)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse drag in a grouped ItemsStackPanel ListView with group padding, held over a group header and then over the padding below a group, raises DragOver, completes, and keeps the item count.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GroupedVirtualizingStackPanelReorderDragWhileScrolling)
            TEST_METHOD_PROPERTY(L"Description", L"A mouse drag of the first item of a grouped ListView with a VirtualizingStackPanel items panel, during which Down is pressed and the list is scrolled far down and back, completes and keeps the item count.")
        END_TEST_METHOD()
    };

} } } } } }
