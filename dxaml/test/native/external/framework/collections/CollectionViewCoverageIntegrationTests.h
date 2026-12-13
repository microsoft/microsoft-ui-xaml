// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    // CollectionViewSource views and groups: custom property provider, currency and incremental-loading contracts.
    class CollectionViewCoverageIntegrationTests : public WEX::TestClass<CollectionViewCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CollectionViewCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ViewCustomPropertyProviderContract)
            TEST_METHOD_PROPERTY(L"Description", L"A CollectionViewSource view reports the ICollectionView metadata type and CollectionView string, has no indexed properties or unknown properties, and its HasMoreItems/CollectionGroups custom properties read the target view (plain, grouped and incremental sources).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ViewCustomPropertiesResolveThroughBindings)
            TEST_METHOD_PROPERTY(L"Description", L"Bindings with a CollectionViewSource DataContext resolve HasMoreItems and CollectionGroups on the view, and an empty path shows the view's string representation.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CurrentChangingCancelsEveryMoveCurrentOperation)
            TEST_METHOD_PROPERTY(L"Description", L"A CurrentChanging handler that cancels makes every MoveCurrentTo* call return false without moving or raising CurrentChanged; after the handler is removed moves succeed, and a source removal raises a non-cancelable CurrentChanging.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CurrentChangingEventArgsConstructorSetsIsCancelable)
            TEST_METHOD_PROPERTY(L"Description", L"CurrentChangingEventArgs created as cancelable start uncancelled and accept Cancel; created as non-cancelable they reject Cancel with E_UNEXPECTED and stay uncancelled; the default constructor creates cancelable args.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RemovingItemBeforeCurrentShiftsCurrentPosition)
            TEST_METHOD_PROPERTY(L"Description", L"Removing a source item before the current item decrements CurrentPosition (only CurrentPosition changes), removing a later item changes nothing, and removing the current item moves currency to the next item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReadOnlyAndIterableViewsRejectLoadMoreItems)
            TEST_METHOD_PROPERTY(L"Description", L"Views over a read-only vector view, an iterable-only source and a grouped source report no more items and fail LoadMoreItemsAsync with E_NOTIMPL while their items stay unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CollectionViewGroupCustomPropertyProviderContract)
            TEST_METHOD_PROPERTY(L"Description", L"Collection view groups report the ICollectionViewGroup metadata type and no indexed properties; a null group key yields an empty group whose string representation is the CollectionViewGroup class name.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DetachedGroupItemChangesDoNotReachView)
            TEST_METHOD_PROPERTY(L"Description", L"Item changes in a live group are reported at the flattened index; after the group is removed from the source its item changes no longer reach the view while the group's items still update; a group whose view was replaced keeps tracking its source items and the new view is unaffected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ViewCustomPropertiesAreReadOnly)
            TEST_METHOD_PROPERTY(L"Description", L"The view's CurrentItem/CurrentPosition/IsCurrentAfterLast/IsCurrentBeforeFirst custom properties report their primitive type, CanRead true and CanWrite false; SetValue, GetIndexedValue and SetIndexedValue fail with E_NOTIMPL and leave the currency unchanged; a group's Group property is not writable and its SetValue fails with E_NOTIMPL leaving the group key and items unchanged; the property object answers QueryInterface for ICustomProperty (same COM identity) and for every IID it reports from GetIids, which include ICustomProperty.")
        END_TEST_METHOD()
    };

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Collections
