// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace SelectorAutomationCoverage {

    // Selector automation peers: UIA selection events, the public peer constructors, the SelectionItem provider on
    // item peers, and the GridView item data peer's ScrollItem provider.
    class SelectorAutomationCoverageIntegrationTests : public WEX::TestClass<SelectorAutomationCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SelectorAutomationCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") // Like ListBoxAutomationIntegrationTests: in-proc UIA client + per-test ShutdownXaml.
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifySelectionEventsRaisedForUiaListeners)
            TEST_METHOD_PROPERTY(L"Description", L"With UIA selection listeners on a ListView, each selection change raises ElementSelected (one item added and one selected), ElementAddedToSelection/ElementRemovedFromSelection per changed item, or Selection Invalidated on the list when more than 20 items change; an unchanged selection raises nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBaseSelectorAutomationPeerOverListBox)
            TEST_METHOD_PROPERTY(L"Description", L"A SelectorAutomationPeer constructed for a ListBox (directly or through a derived peer returned by a ListView subclass) is a List that provides the Selection pattern itself, reports CanSelectMultiple from the selection mode and returns the selected items through the derived item peers; a null owner is rejected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectorItemAutomationPeerPublicConstructor)
            TEST_METHOD_PROPERTY(L"Description", L"SelectorItemAutomationPeers constructed for ListView items select, add to and remove from the selection (in Single mode, adding selects the item when nothing is selected), report IsSelected and the list's peer as SelectionContainer; null item or parent is rejected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySelectionItemPatternRejectedWhenDisabled)
            TEST_METHOD_PROPERTY(L"Description", L"On a disabled ListView, Select, AddToSelection and RemoveFromSelection of the item peers fail with UIA_E_ELEMENTNOTENABLED and leave the selection unchanged, and IsSelected either fails with UIA_E_ELEMENTNOTENABLED or reports the real state; after re-enabling, AddToSelection works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyGridViewItemDataPeerScrollIntoView)
            TEST_METHOD_PROPERTY(L"Description", L"The ScrollItem provider of a GridView item data peer scrolls an unrealized item into the GridView viewport (a repeated call keeps the offset), and for a non-scrollable GridView nested in a ScrollViewer brings the item into the outer viewport.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyListBoxItemDataPeerScrollIntoViewAndRealize)
            TEST_METHOD_PROPERTY(L"Description", L"A realized ListBoxItem's own peer is a ListItem named ListBoxItem; the data peers of unrealized ListBox items provide ScrollItem and VirtualizedItem themselves, and ScrollIntoView and Realize bring each item's container inside the ListBox bounds.")
        END_TEST_METHOD()
    };

} } } } } }
