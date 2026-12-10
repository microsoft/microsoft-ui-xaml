// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class XamlCompositionInteropCoverageIntegrationTests : public WEX::TestClass<XamlCompositionInteropCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(XamlCompositionInteropCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyXamlCompositionBrushBaseDefaultOverridesAndPerXamlRootBrushes)
        TEST_METHOD_PROPERTY(L"Description", L"A XamlCompositionBrushBase subclass calling the base OnConnected/OnDisconnected is connected and disconnected once; CompositionBrush round-trips; per-XamlRoot brushes can be set, read and cleared, and invalid roots or brushes are rejected.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyXamlCompositionBrushBasePrivateElementConnected)
        TEST_METHOD_PROPERTY(L"Description", L"A composed XamlCompositionBrushBase implementing the private overrides gets OnElementConnected once per newly connected element until the brush is disconnected.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyXamlLightBaseImplementations)
        TEST_METHOD_PROPERTY(L"Description", L"A plain XamlLight and a XamlLight subclass without GetId/OnConnected/OnDisconnected overrides can enter, leave and re-enter the tree; they target nothing while a light with an id targets its element; CompositionLight round-trips.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyBrushAnimationObjectPopulatePropertyInfo)
        TEST_METHOD_PROPERTY(L"Description", L"IAnimationObject.PopulatePropertyInfo on a built-in brush is not implemented, validates its arguments and fails while a non-strict-only property is in use.")
    END_TEST_METHOD()
};

} } } } } }
