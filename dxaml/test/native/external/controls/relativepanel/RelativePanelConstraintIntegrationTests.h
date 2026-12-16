// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RelativePanel {

    class RelativePanelConstraintIntegrationTests : public WEX::TestClass<RelativePanelConstraintIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RelativePanelConstraintIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyAlignEdgesWithSibling)
            TEST_METHOD_PROPERTY(L"Description", L"AlignLeftWith/AlignTopWith/AlignRightWith/AlignBottomWith align a child's edges with a sibling referenced by name or by element, re-target and clear correctly, and size an auto-sized panel.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAlignCentersWithSibling)
            TEST_METHOD_PROPERTY(L"Description", L"AlignHorizontalCenterWith/AlignVerticalCenterWith center a child on a sibling referenced by name or by element; an edge alignment with the panel takes precedence over the center alignment.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAlignWithPanelEdgesAndCenters)
            TEST_METHOD_PROPERTY(L"Description", L"The Align*WithPanel properties position children against the panel's content rectangle (inside asymmetric border and padding) and False behaves like unset.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyEmptyStringConstraintsAreIgnored)
            TEST_METHOD_PROPERTY(L"Description", L"An empty string for any sibling-reference property leaves the child unconstrained (no exception), unlike an unknown name, and replaces a previous element constraint.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAutoSizedPanelIncludesAlignedChildrenLargerThanAnchors)
            TEST_METHOD_PROPERTY(L"Description", L"An auto-sized RelativePanel desires the extent of children aligned with a smaller sibling (left, top or bottom edge, horizontal or vertical center), not only the sibling's extent.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
