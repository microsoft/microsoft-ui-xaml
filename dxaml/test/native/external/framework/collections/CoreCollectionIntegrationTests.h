// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Collections {

    class CoreCollectionIntegrationTests : public WEX::TestClass<CoreCollectionIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CoreCollectionIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(DoubleCollectionInsertAtSizeAppends)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that DoubleCollection.InsertAt at the current Size (including on an empty collection) appends the value after the existing values. Inserting before the end is not covered: CDoubleCollection::Insert stores the unconverted input value for indexes before the end (asserts on chk builds), so in-range InsertAt legs are omitted until that is fixed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoubleCollectionRemoveAtAndRemoveAtEnd)
            TEST_METHOD_PROPERTY(L"Description", L"Validates DoubleCollection.RemoveAt at the front and middle and RemoveAtEnd, and that RemoveAt/SetAt at or past the end and RemoveAtEnd on an empty collection fail without changing the collection. In-range SetAt is not covered: it inserts before the end, where CDoubleCollection::Insert stores the unconverted input value (asserts on chk builds), so in-range SetAt legs are omitted until that is fixed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoubleCollectionGetAtAndIndexOf)
            TEST_METHOD_PROPERTY(L"Description", L"Validates DoubleCollection.GetAt for every index and IndexOf for present, duplicated and absent values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoubleCollectionGetAtPastEndFails)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that DoubleCollection.GetAt with an index equal to Size fails instead of returning a value, and leaves the collection unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoubleCollectionFromStringHandlesWhitespaceAndRejectsGarbage)
            TEST_METHOD_PROPERTY(L"Description", L"Validates DoubleCollection creation from strings (whitespace-only gives an empty collection, comma/space separated values parse in order, non-numeric text is rejected) and from x:Double items in markup.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyObjectCollectionSetAtReplacesItemAndRaisesItemChanged)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that DependencyObjectCollection.SetAt at the first and last index replaces the item, keeps Size, removes the old item and raises a single ItemChanged VectorChanged notification for that index.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyObjectCollectionRejectsNullAndAssociatedItems)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that DependencyObjectCollection rejects SetAt/InsertAt of a null item, SetAt of an element that is already a child of a panel, SetAt past the end, InsertAt past the end and RemoveAt at Size (E_INVALIDARG), without changing the collection or raising VectorChanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyObjectCollectionHoldsEasingFunctionItems)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that easing functions can be added to, read from and removed from a DependencyObjectCollection, and remain usable by an animation afterwards.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EasingFunctionInCollectionResolvesBindingThroughOwner)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a {Binding} without a source on a property of an easing function held by a DependencyObjectCollection resolves against the DataContext of the element that owns the collection (the collection gives the easing function an inheritance context).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ChildCollectionsRejectParentedElementsAndCycles)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that inserting an element that already has a parent, an ancestor of the collection owner, or a DependencyObjectCollection into itself fails and leaves every collection and parent unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BindingToCollectionCountReadsItemCount)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Binding with Path Count on a DoubleCollection or a UIElementCollection source shows the number of items, that a binding applied after an Append shows the new count, and that a binding to an unknown path shows its FallbackValue.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(AppendingObjectFromAnotherXamlThreadFails)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that, on a second XAML thread, appending a transform created on the test's XAML thread to a TransformCollection fails with RPC_E_WRONG_THREAD without changing the collection, while a transform created on the second thread is appended.")
                        TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // Ends its own test host if the second XAML thread does not finish.
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ChildCollectionModifiedDuringMeasureFails)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that appending to a panel's Children from a child's MeasureOverride fails with E_NER_INVALID_OPERATION without changing Children, and that the same append succeeds outside layout.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UIElementCollectionMoveValidatesIndexes)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that UIElementCollection.Move rejects an old or new index equal to Size with E_INVALIDARG, ignores a move to the same index and reorders the children for valid indexes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ActivatedUIElementCollectionIsEmptyAndOwnerless)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a UIElementCollection created as a XAML root object is empty and, having no owner panel, rejects Append with E_POINTER without changing its size.")
        END_TEST_METHOD()
    };

} } } } } }
