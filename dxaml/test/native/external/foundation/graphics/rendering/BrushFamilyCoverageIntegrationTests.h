// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class BrushFamilyCoverageIntegrationTests : public WEX::TestClass<BrushFamilyCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(BrushFamilyCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyLinearGradientBrushAngleFactorySetsEndPointFromAngle)
        TEST_METHOD_PROPERTY(L"Description", L"The LinearGradientBrush(stops, angle) constructor keeps the supplied stop collection, leaves the start point at the origin and sets the end point to the unit vector (cos, sin) of the angle in degrees, including negative angles and angles past a full turn; a missing or already used stop collection is rejected.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyLinearGradientBrushAngleFactoryRendersAlongAngle)
        TEST_METHOD_PROPERTY(L"Description", L"Rectangles painted with LinearGradientBrush(stops, angle) show the gradient running left to right for 0 degrees, top to bottom for 90 degrees and diagonally for 45 degrees, and pad with the first stop color when the angle points away from the box.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyBrushCollectionInsertAtOrderingAndBounds)
        TEST_METHOD_PROPERTY(L"Description", L"BrushCollection.InsertAt inserts at the front, middle and end in order, rejects indexes past the end and missing brushes without changing the collection, and keeps the brushes it holds.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyBrushCollectionRemoveAtSetAtAndClear)
        TEST_METHOD_PROPERTY(L"Description", L"BrushCollection.RemoveAt, RemoveAtEnd, SetAt and Clear remove or replace the requested brushes in order, reject indexes past the end and missing brushes without changing the collection, leave the removed brushes intact and usable elsewhere, and allow the collection to be filled again.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyXamlCompositionBrushBaseOnElementConnectedFailureFailsConnect)
        TEST_METHOD_PROPERTY(L"Description", L"When the private OnElementConnected override of a XamlCompositionBrushBase fails, painting a live element with the brush fails with that error; the override is called once for that element, and a succeeding override connects another element normally.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyXamlCompositionBrushBasePerXamlRootBrushIsRendered)
        TEST_METHOD_PROPERTY(L"Description", L"An element painted with a XamlCompositionBrushBase that has a composition brush for its XamlRoot renders that brush instead of the brush set on the XamlCompositionBrushBase itself, while an element painted with another brush without a per-XamlRoot brush renders the brush set on it.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyAnimatedSharedXamlCompositionBrushIsClonedPerElement)
        TEST_METHOD_PROPERTY(L"Description", L"Animating the opacity of a XamlCompositionBrushBase shared by two elements through one element's brush path gives that element its own brush with the animated opacity and leaves the other element on the unchanged shared brush.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyTileBrushSubclassDefaultsAndProperties)
        TEST_METHOD_PROPERTY(L"Description", L"An application-defined TileBrush subclass can be created and gets the TileBrush default alignment, stretch and opacity; its tile properties and Brush properties can be changed and read back.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyVirtualSurfaceImageBrushInResourceDictionaryReportsVisibleBounds)
        TEST_METHOD_PROPERTY(L"Description", L"A VirtualSurfaceImageSource painted through an ImageBrush that is also stored in a ResourceDictionary still reports the part of the surface visible through the element that uses the brush, and the visible part follows the scroll offset.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyImageBrushWithNanTransformStillLoadsAndRendersAfterItsTransformIsReset)
        TEST_METHOD_PROPERTY(L"Description", L"An ImageBrush whose Transform is a MatrixTransform with NaN scale factors still opens its image and keeps its element's layout size, and once the transform is replaced by an identity transform the element renders the image.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyElementWithTransform3DKeepsRenderingAfterADeviceReset)
        TEST_METHOD_PROPERTY(L"Description", L"After the composition device is reset, an element with a CompositeTransform3D keeps its layout size, accepts a change of the transform, and renders its fill once the transform is set back to identity.")
    END_TEST_METHOD()
};

} } } } } }
