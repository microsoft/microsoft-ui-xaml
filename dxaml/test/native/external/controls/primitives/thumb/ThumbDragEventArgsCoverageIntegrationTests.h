// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Thumb {

    class ThumbDragEventArgsCoverageIntegrationTests : public WEX::TestClass<ThumbDragEventArgsCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ThumbDragEventArgsCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"2b4b21d5-e5c0-4fad-bed4-62030fe191a1;eadeac67-1552-4876-a67e-dc1fcb8a6e25;bdc5c68b-03c1-4217-832c-4c09f99946f4")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(DragStartedEventArgsConstructorPreservesOffsets)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the public DragStartedEventArgs constructor stores HorizontalOffset and VerticalOffset independently, including signed zeros, extremes, infinities and NaN.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DragDeltaEventArgsConstructorPreservesChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the public DragDeltaEventArgs constructor stores HorizontalChange and VerticalChange independently, including signed zeros, extremes, infinities and NaN.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedDragStartedAndDeltaEventArgsKeepConstructorValues)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that app classes deriving from DragStartedEventArgs and DragDeltaEventArgs are composed correctly and expose the constructor values through the base type.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DragStartedAndDeltaFactoriesValidateAbiArgumentsAndIdentity)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the ABI activation factories (argument validation, inner object), the runtime class names and the interfaces reported by GetIids for both drag event args types and their factories.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DragStartedAndDeltaEventArgsRejectCrossThreadAccess)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that DragStartedEventArgs and DragDeltaEventArgs getters fail with RPC_E_WRONG_THREAD off the owning UI thread and keep their values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ThumbMouseDragReportsStartPointInParentCoordinates)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a mouse drag of a Thumb raises DragStarted with the press point in the Thumb's parent coordinates, for two different press points.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } } }
