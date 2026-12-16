// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class GradientBrushCoverageIntegrationTests : public WEX::TestClass<GradientBrushCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(GradientBrushCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyAnimatedSharedGradientBrushIsClonedPerElement)
        TEST_METHOD_PROPERTY(L"Description", L"Animating a gradient brush through an element property path gives that element its own copy of the brush with equal properties and stops, leaves other elements on the shared brush, and does not copy it again for a second animation.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyGradientStopCollectionInsertAtOrdering)
        TEST_METHOD_PROPERTY(L"Description", L"GradientStopCollection.InsertAt inserts at the front, middle and end in order and rejects indexes past the end without changing the collection.")
    END_TEST_METHOD()
};

} } } } } }
