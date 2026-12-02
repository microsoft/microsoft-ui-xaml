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
    };

} } } } } }
