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
            TEST_METHOD_PROPERTY(L"Description", L"Replacing ItemsSource entries deselects a replaced selected item, selects a replacing pre-selected container and refreshes a null item.")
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
    };

} } } } } }
