// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    class LayoutManagerIntegrationTests : public WEX::TestClass<LayoutManagerIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(LayoutManagerIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"f62323d4-fd46-4c98-aa85-334db95ba8f6;27f34780-4ef6-4102-929f-29737dfda1b9")
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            //
            // Platform:Any
            //
            BEGIN_TEST_METHOD(ValidateEffectiveViewportChanged)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that the EffectiveViewportChanged event fires correctly.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ValidateEffectiveViewportChangedUnregistration)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that the EffectiveViewportChanged event can be unregistered correctly.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ValidateEffectiveViewportChangedWithNonInvertibleTransform)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a non-invertible transform reports an invalid viewport instead of failing the layout pass.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ValidateEffectiveViewportChangedWithNonInvertibleTransformBetweenViewports)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that a non-invertible transform between two nested viewports (a 0 scale on the inner viewport, or a singular matrix on an element between the viewports that is not on the listener's own transform to the inner viewport) reports exactly the invalid effective and max viewport to a listener inside the inner viewport, that a finite viewport is reported again once the transform is restored, and that a viewport moved within the outer viewport reports the viewport of its new position.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ThrowsExceptionIfLayoutIsInvalidatedDuringViewportWalk)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that the IsViewport override cannot be used to invalidate layout.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ThrowsExceptionOnInvalidateViewportForNonScrollers)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that calling InvalidateViewport throws an exception unless the element has been registered as a scroller.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ValidateStaticInvalidateViewportRaisesEffectiveViewportChanged)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that UIElement.InvalidateViewport re-evaluates the effective viewport of content moved without a layout pass inside a scroll port that is not a subclass.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ThrowsExceptionOnStaticInvalidateViewportForNonScrollers)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that UIElement.InvalidateViewport throws for a null element or an element that has not been registered as a scroll port.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ThrowsExceptionOnStaticInvalidateViewportFromAnotherXamlThread)
                TEST_METHOD_PROPERTY(L"Description", L"Validates that UIElement.InvalidateViewport throws RPC_E_WRONG_THREAD when called from a different XAML thread than the one that owns the element.")
            END_TEST_METHOD()
    };

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Layout
