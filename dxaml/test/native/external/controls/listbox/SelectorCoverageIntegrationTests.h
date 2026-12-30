// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SelectorCoverage {

    class SelectorCoverageIntegrationTests : public WEX::TestClass<SelectorCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SelectorCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyListBoxArrowKeysScrollAcrossOrientation)
            TEST_METHOD_PROPERTY(L"Description", L"Arrow keys across the orientation scroll the viewport; boundary keys scroll without changing selection; RTL swaps Left/Right in a horizontal ListBox.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyListBoxNavigationSkipsDisabledItems)
            TEST_METHOD_PROPERTY(L"Description", L"Up/Down skip disabled ListBoxItems and leave selection and focus alone when no enabled item remains in that direction.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyListBoxPageKeysWithoutFocusedItemOrScrollHost)
            TEST_METHOD_PROPERTY(L"Description", L"Page/Home keys with a scrolled-away focused item, a focused null data item, without a focused item, without a ScrollViewer, and ScrollIntoView when the ScrollViewer content is not the ItemsPresenter.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHandledKeyDownIsIgnoredBySelector)
            TEST_METHOD_PROPERTY(L"Description", L"A KeyDown already handled before reaching the Selector does not change selection or focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectedItemsVectorRemoveAndReplace)
            TEST_METHOD_PROPERTY(L"Description", L"Removing and replacing entries of SelectedItems updates selection and raises SelectionChanged with the exact delta.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyItemsSourceReplaceUpdatesSelection)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing ItemsSource entries deselects a replaced selected item, selects a replacing pre-selected container (also in the selected slot) and refreshes a null item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySwitchToSingleModeTrimsMultipleSelection)
            TEST_METHOD_PROPERTY(L"Description", L"Switching a ListView and a ListBox with three selected items from Multiple to Single raises a SelectionChanged that removes every selected item except the one at SelectedIndex and adds none, with those containers deselected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCollectionViewSynchronizationResumesAndStops)
            TEST_METHOD_PROPERTY(L"Description", L"Switching SelectionMode to Single starts CurrentItem synchronization; replacing the view with a plain vector stops it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyXamlInitReplaysSelectedValueAndItem)
            TEST_METHOD_PROPERTY(L"Description", L"SelectedValue/SelectedValuePath and SelectedItem set in markup are applied after the items are parsed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionApiRejectsInvalidRequests)
            TEST_METHOD_PROPERTY(L"Description", L"Out-of-range SelectedIndex and multi-item selection in Single mode fail and leave the selection unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyComboBoxCtrlClickTogglesSelectedItem)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+click on a ComboBoxItem toggles its selection and closes the drop-down.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGetIsSelectionActive)
            TEST_METHOD_PROPERTY(L"Description", L"Selector.GetIsSelectionActive follows keyboard focus on a focusable ListView and rejects null.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyListViewHeaderPageKeysScrollViewport)
            TEST_METHOD_PROPERTY(L"Description", L"Page/Home/End keys from a focused ListView header scroll the viewport by pages, vertically and in a horizontal RTL list.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHorizontalScrollIntoViewAlignment)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollIntoView Leading/Default alignment on a horizontal non-virtualizing ListView.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHorizontalHeaderKeyboardAnimatedBringIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"Animated bring-into-view of a horizontal ListView header and footer; keyboard scroll past the first item is animated only with animated keyboard scrolling.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionInfoSourceReceivesRangeRequests)
            TEST_METHOD_PROPERTY(L"Description", L"A multi-select ListView over an ISelectionInfo items source forwards SelectAll, SelectRange, a click and Shift+clicks to the source as exact range requests: the Shift+click range is selected while the source reports the anchor as selected and deselected otherwise.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyListBoxNavigationSkipsDisabledContainersOfDataItems)
            TEST_METHOD_PROPERTY(L"Description", L"In a ListBox bound to string items, Down/Up arrow navigation skips the item whose generated container is disabled and selects and focuses the next enabled one.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHorizontalVirtualizingListBoxHomeKey)
            TEST_METHOD_PROPERTY(L"Description", L"Home and End on a horizontally scrolled ListBox with a horizontal VirtualizingStackPanel select and focus the first and the last item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPageDownWithScrollViewerTemplateWithoutPresenter)
            TEST_METHOD_PROPERTY(L"Description", L"When the ListBox's ScrollViewer template has no ScrollContentPresenter, PageDown/PageUp use the ScrollViewer's own bounds as the page: PageDown selects and focuses the last fully visible item and PageUp the first.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNullItemContainersShowDataPlaceholderState)
            TEST_METHOD_PROPERTY(L"Description", L"With a StackPanel and an ItemsStackPanel items panel, a ListView item container whose data item is null (replaced or inserted as null) is in the DataPlaceholder state and every other container (including one whose item was restored) in DataAvailable.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectAllInListBox)
            TEST_METHOD_PROPERTY(L"Description", L"ListBox.SelectAll fails with E_NOT_SUPPORTED in Single mode without changing the selection or raising SelectionChanged, and selects every item of an empty selection with one SelectionChanged in Multiple and Extended mode.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionAnchorFollowsItemsChangesInListBox)
            TEST_METHOD_PROPERTY(L"Description", L"In an Extended ListBox, Shift+arrow ranges start at the clicked anchor item after items are inserted or removed before or after it; Shift+Up above the anchor selects up to the anchor; replacing or removing the selected anchor item drops it from the selection, after Clear a new click and Shift+Down select a fresh range, an insertion at the anchor index moves the anchor with its item, replacing another item keeps the anchor, and replacing or removing the anchor item drops the anchor so the next Shift range starts at the first item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyKeyboardSelectionModifiersInListBox)
            TEST_METHOD_PROPERTY(L"Description", L"Enter toggles the focused item in a Multiple ListBox, Ctrl+Space toggles it in Single mode, Ctrl+Shift+click adds the anchor range to the selection in Extended mode, Ctrl+Shift+Space inside the selected anchor range changes nothing, and Shift+Up replaces a selection that includes an item outside the anchor range while Ctrl+Shift+Up adds the range to it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHandledKeyDownIsIgnoredByListBox)
            TEST_METHOD_PROPERTY(L"Description", L"A KeyDown already handled before reaching the ListBox does not change selection or focus; unhandled, the same key moves the selection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClickOnForeignSelectorItemContainerInListBox)
            TEST_METHOD_PROPERTY(L"Description", L"A ListBox whose containers are ComboBoxItems selects and pointer-focuses a clicked container, and a Ctrl+click deselects it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPointerHandledByItemContentIsIgnoredByComboBox)
            TEST_METHOD_PROPERTY(L"Description", L"A click on a Button inside an open ComboBox's item raises Click once without selecting the item or closing the drop-down, a click on an item whose own PointerReleased handling marks the release handled does not select it or close the drop-down either, and a click on a plain item selects it and closes the drop-down.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPressAndHoldOnItemSelectsInComboBox)
            TEST_METHOD_PROPERTY(L"Description", L"In an open ComboBox, a press-and-hold (right tap) on an item selects it and closes the drop-down, while a press-and-hold whose RightTapped an app handler marks handled, or that a MenuFlyoutItem inside the item takes, neither selects the item nor closes the drop-down.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyListViewSelectedValueSetBeforeItemsSourceSelectsItem)
            TEST_METHOD_PROPERTY(L"Description", L"A ListView SelectedValue set before ItemsSource (the x:Bind order) selects the matching item once ItemsSource is set.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectedValueSetBeforeSelectionInfoSourceSelectsThroughSource)
            TEST_METHOD_PROPERTY(L"Description", L"A SelectedValue set on a ListView before its first ItemsSource, an ISelectionInfo source, selects the matching item through the source: SelectedRanges and the source report it, not only SelectedIndex.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPendingSelectedIndexWinsOverPendingSelectedValueWithSelectionInfoSource)
            TEST_METHOD_PROPERTY(L"Description", L"With both SelectedIndex and SelectedValue set on a ListView before its ISelectionInfo ItemsSource, the pending index keeps priority: the value doesn't select its item, and the index is selected once the source has enough items.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionInfoPathSelectionClearsPendingSelectedValue)
            TEST_METHOD_PROPERTY(L"Description", L"With an ISelectionInfo ItemsSource, a SelectedValue set before the items and resolved by a later SelectedValuePath change no longer moves the selection when another item with that value is added to the source.")
        END_TEST_METHOD()
    };

} } } } } }
