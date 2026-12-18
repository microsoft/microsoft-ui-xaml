// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <memory>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Styles {

    class StyleWithXBindTests
    {

    public:
        StyleWithXBindTests();

        BEGIN_TEST_CLASS(StyleWithXBindTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")

            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)

        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

#pragma region Simulated x:Bind
        // These tests employ the moral equivalent of x:Bind, by placing an x:ConnectionId and x:Name on the "x:Bound"
        // Setters, thus presenting them to the parser the same way XamlCompiler would, as well as allowing them to be
        // manipulated from code-behind

        BEGIN_TEST_METHOD(BasicXBind_Simulated)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that changes to mutable Setter.Value are reflected by controls with applied Style")
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BasicXBindWithFaultIn_Simulated)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that changes to mutable Setter.Value are reflected by controls with applied Style even when Style is faulted in")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XBindInBaseStyle_Simulated)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that changes to mutable Setter.Value in a base Style are reflected in controls using a derived Style")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XBindInBaseStyleWithFaultIn_Simulated)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that changes to mutable Setter.Value in a base Style are reflected in controls using a derived Style even when faulted in")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ChangeAppliedStyle)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that x:Bind in Styles works when the applied Style is changed")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XBindInImplicitStyle_Simulated)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that changes to mutable Setter.Value are reflected by controls with applied implicit Style")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XBindInStyleOverriddenByLocalValue_Simulated)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that changes to mutable Setter.Value don't affect effective value if there is a local value override")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XBindInStyleMultipleProperties_Simulated)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that multiple Setters with x:Bind that have the same Property work as expected (last Setter wins)")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DestroyedStyledElementsDoNotAccumulate)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that destroyed elements that used a Style with mutable Setters do not keep allocations alive, and that live elements still get Setter changes")
        END_TEST_METHOD()

#pragma endregion

#pragma region Deferred setter values
        BEGIN_TEST_METHOD(VisualStateSetterValueConnectionIdRealizedBeforeLoading)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a VSM child-stream connection ID realizes its containing setter value before Loading")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DeferredElementSetterValueConnectionIdRealizedBeforeLoading)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that deferred-element connection IDs create setter placeholders for bound x:Load without loading false children")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ResourceDictionarySetterValueConnectionIdRealizedBeforeLoading)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a connection ID in a setter value's resources is realized before Loading")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NestedStyleSetterValueConnectionIdRealizedBeforeLoading)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a connection ID in a nested style's setter value realizes both styles' values before Loading")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NestedStyleWithConnectionIdInTemplateRemainsDeferred)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that connection IDs in a nested style's template body do not realize the outer setter value")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NestedSetterValueConnectionIdRealizedBeforeLoading)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that an object nested in a deferred setter value with a connection ID is realized before Loading")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetterValueRootConnectionIdRealizedBeforeLoading)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a deferred setter value with a connection ID on its root is realized before Loading")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetterValueWithoutConnectionIdRemainsDeferred)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that setter values without connection IDs stay deferred next to and between connection-bearing setter values")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetterValueWithConnectionIdInTemplateRemainsDeferred)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that connection IDs inside a deferred template body do not realize the template setter value or neighboring setter values")
        END_TEST_METHOD()
#pragma endregion

    private:
        void XBindInBaseStyle_Simulated_Helper(bool faultIn);
        void BasicXBind_Simulated_Helper(bool faultIn);
    };
} } } } } }
