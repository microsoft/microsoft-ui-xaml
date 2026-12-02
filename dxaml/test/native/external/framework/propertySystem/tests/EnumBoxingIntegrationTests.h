// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    class EnumBoxingIntegrationTests : public WEX::TestClass<EnumBoxingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(EnumBoxingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(BoxesAutomationEnumsRoundTripThroughObjectProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that every Microsoft.UI.Xaml.Automation and Microsoft.UI.Xaml.Automation.Peers enum with a known WinRT box converts from its first and last member names to an IReference box with the member value and runtime class name, and that the box round-trips through the Object-typed FrameworkElement.Tag property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BoxesControlsEnumsRoundTripThroughObjectProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the member-name conversion, runtime class name and FrameworkElement.Tag round trip for Microsoft.UI.Xaml.Controls(.Primitives) enum types.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BoxesMediaAndAnimationEnumsRoundTripThroughObjectProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the member-name conversion, runtime class name and FrameworkElement.Tag round trip for Microsoft.UI.Xaml.Media, Media.Animation and Media.Imaging enum types.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BoxesCoreInputAndPlatformEnumsRoundTripThroughObjectProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the member-name conversion, runtime class name and FrameworkElement.Tag round trip for core XAML, input, data, navigation and Windows platform enum types known to XAML.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BoxesPrivateFeatureEnumsRoundTripThroughObjectProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the member-name conversion, runtime class name and FrameworkElement.Tag round trip for the input-validation and panel-scrolling enum types.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EnumConversionRejectsUnknownMemberAndKeepsTag)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that converting an unknown member name to an enum type fails with E_INVALIDARG and leaves a previously stored enum box on FrameworkElement.Tag unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EnumNumericMemberStringsMapToNamedMembers)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that decimal member values convert to the same enum value as the member names, and that re-storing an equal enum value on FrameworkElement.Tag keeps that value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EnumBoxesSetOnEnumTypedPropertiesReadBackAsTypedValues)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that enum boxes produced by XamlBindingHelper.ConvertValue, set through SetValue on properties whose type is that enum (AutomationAnnotation.Type, ListBox.SelectionMode, EasingFunctionBase.EasingMode, Timeline.FillBehavior, TileBrush.AlignmentX, and attached properties registered as BindingMode and GridUnitType), are read back through the typed properties and GetValue as the same member, and that a second member replaces the first.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EqualEnumBoxStoredOnObjectPropertyDoesNotRaiseChangedCallback)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that storing on an Object-typed attached property an enum box equal to the stored one (converted from the member's decimal value instead of its name) does not invoke the property's PropertyMetadata changed callback, while storing a different member of the same enum invokes it once.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EnumBoxesOfEveryTableTypeCompareByValueOnObjectProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates, for every enum type of the conversion tables except the input-validation types, that storing on an Object-typed attached property a second box of the stored member does not invoke the PropertyMetadata changed callback, while storing the last member and then the first member again invokes it once each.")
        END_TEST_METHOD()
    };

} } } } } }
