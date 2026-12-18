// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    class RuntimeCollectionsIntegrationTests : public WEX::TestClass<RuntimeCollectionsIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RuntimeCollectionsIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(LinguisticAlternativesEmptyViewContract)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that TextBox.GetLinguisticAlternativesAsync without an IME composition completes synchronously with an empty string view whose read, bounds and iterator operations follow the IVectorView/IIterator contract.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LinguisticAlternativesViewIteratesFromMtaThread)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the agile empty linguistic alternatives view can be iterated from an MTA thread-pool thread with the same results as on the UI thread.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectedItemsRemoveAtEndAndViewIndexOf)
            TEST_METHOD_PROPERTY(L"Description", L"Validates ListView.SelectedItems GetView().IndexOf, RemoveAtEnd notifications and selection sync, and that RemoveAtEnd on an empty SelectedItems fails with E_BOUNDS without a notification.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CollectionObjectsReportIidsFromGetIids)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that IInspectable::GetIids on ListView.SelectedItems, its view and iterator, Hub.SectionHeaders, Hub.SectionsInView and a grouped CollectionViewGroup.GroupItems reports their public collection interfaces.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HubReadOnlyCollectionsRejectMutation)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that every mutating method of Hub.SectionHeaders and Hub.SectionsInView fails with E_NOTIMPL and leaves the collections unchanged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CollectionViewOverBindableSourceForwardsVectorOperations)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a CollectionViewSource view over an IBindableVector + INotifyCollectionChanged source forwards writes, GetView and incremental loading to the source and raises matching VectorChanged notifications.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{CollectionMoveNotifications:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CollectionViewOverBindableSourceGetViewWithMoveNotifications)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that with CollectionMoveNotifications enabled a CollectionViewSource view over a bindable INCC source projects a Move as remove/insert states that the view and a GetView obtained during the notification both report, rejects out-of-range reads and writes and reports an item that is in neither the source nor the moved items as not found during the notification, keeps GetView consistent afterwards, and projects a two-item Add as two insertions during which a missing item is not found.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{CollectionMoveNotifications:true}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemCollectionViewIteratorAndReentrancyContract)
            TEST_METHOD_PROPERTY(L"Description", L"Validates ItemsControl.Items iteration and GetView for direct items and ItemsSource, that GetView with a null out pointer fails through the ABI, and that modifying Items from its own VectorChanged handler fails with E_UNEXPECTED.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DisconnectChildrenRecursiveClearsDirectItemsOnly)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that VisualTreeHelper.DisconnectChildrenRecursive disconnects and clears directly added ItemsControl items but leaves ItemsSource-generated items intact.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
