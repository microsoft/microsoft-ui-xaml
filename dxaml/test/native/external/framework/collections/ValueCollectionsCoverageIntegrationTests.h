// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    // Value-type collections: DO-backed Point/Double/TextRange collections and the non-DO value-type collections.
    class ValueCollectionsCoverageIntegrationTests : public WEX::TestClass<ValueCollectionsCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ValueCollectionsCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(PointCollectionVectorAndIteratorContract)
            TEST_METHOD_PROPERTY(L"Description", L"PointCollection inserts at the start, middle and end, reads every point back, finds points only when both coordinates match, and iterates the same sequence; a parsed Polyline.Points reads back its points.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PointCollectionRemovalRemeasuresLivePolyline)
            TEST_METHOD_PROPERTY(L"Description", L"RemoveAt, RemoveAtEnd, SetAt and Append on the Points of a live Polyline change the points as requested and the next layout pass measures the Polyline to the bounds of the new points; RemoveAt past the end fails with E_BOUNDS and keeps the points.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PointCollectionMarkupItemsMustBePoints)
            TEST_METHOD_PROPERTY(L"Description", L"A PointCollection object element with an x:Double item fails to load, while Point items load in order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DoubleCollectionIteratorAndNullViewOut)
            TEST_METHOD_PROPERTY(L"Description", L"DoubleCollection iterates its values in order (an empty one has no current item), GetView returns the same values and GetView with a null out pointer fails.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TextHighlighterRangesIndexOfAndIteration)
            TEST_METHOD_PROPERTY(L"Description", L"TextHighlighter.Ranges finds a range only when start and length both match and iterates its ranges in order.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ZoomSnapPointsValueTypeCollectionContract)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollViewer.ZoomSnapPoints raises VectorChanged for inserts, sets, removals and clears, finds values, returns a matching view, rejects out-of-range reads/writes and empty RemoveAtEnd without changes, reports queryable IIDs, and a removed handler is no longer called.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectedDatesChangedArgsIndexOfDates)
            TEST_METHOD_PROPERTY(L"Description", L"CalendarView SelectedDatesChanged AddedDates and RemovedDates find exactly the selected or deselected date.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TextBoxValidationErrorsIsObservable)
            TEST_METHOD_PROPERTY(L"Description", L"A TextBox's ValidationErrors is a stable, empty, observable vector that reports queryable vector IIDs.")
        END_TEST_METHOD()
    };

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Collections
