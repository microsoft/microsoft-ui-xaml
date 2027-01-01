// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

#include <CustomMetadataRegistrar.h>
#include <memory>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Styles {

    class StyleIntegrationTests
    {

    public:
        StyleIntegrationTests();

        BEGIN_TEST_CLASS(StyleIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"f62323d4-fd46-4c98-aa85-334db95ba8f6;0a9cdf5f-1e1b-4b1d-9659-b354bf5f4ca6")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)

        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(CanStyleSetPropertiesOnCustomControl)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that properties on a custom control can be set via styles")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetPropertiesOnMultipleCustomControls)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that properties on multiple custom controls can be set via styles")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetPropertiesOnMultipleDifferentControls)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that properties on multiple different controls can be set via styles")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetPropertiesOnCustomUserControl)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that properties on a custom user control can be set via styles")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetControlTemplateUsingStaticResource)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that a control template can be set via a style in a static resource")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetControlTemplateDirectlyExplicit)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that a control template can be set via an explicit style directly")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetControlTemplateDirectlyImplicit)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that a control template can be set via an implicit style directly")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseSetterValueAsContent)
            TEST_METHOD_PROPERTY(L"Description",
                L"Check that a Setter's value can be specified as its content")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetterDetectMissingValue)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that if a style setter doesn't have a defined value, a XAML parse exception is thrown")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetterDetectMissingProperty)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that if a style setter doesn't have a defined property, a XAML parse exception is thrown")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetStyleDirectlyInsideElement)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that we can set a style directly inside an element")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleAvailableInCompatModeEvenWhenNotLive)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a style is available in compat mode even when not live")
            // This test expects style to be applied during CreationComplete to test the old mode. Disable the optimization.
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{OptimizeApplyStyles:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleNotAvailableInNewPerfOptInBehaviorWhenNotLive)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a style is not available in the new PerfOptIn behavior when not live")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetStyleDirectlyInsideElement_TargetPropertyPath)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that we can set a style directly inside an element using Setter.Target instead of Setter.Property")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetStyleOnElementWithExistingAttribute)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that we can set a style on an element that already has an attribute defined")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetAttachedDP)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that setting a style can set on an attached DependencyProperty")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetAttachedDP_TargetPropertyPath)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that setting a style can set on an attached DependencyProperty using Setter.Target instead of Setter.Property")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetterDetectNonDP)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that applying a style setter to a non-DependencyProperty results in a XAML parse error")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleSetterDetectNonexistentProperty)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that applying a style setter to a nonexistent property results in a XAML parse error")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetStyleWithTargetTypeAndEmptyControlTemplate)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that setting a style with a target type and a matching, empty ControlTemplate doesn't fail")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetStyleBasedOnAnotherStyle)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a style based on another style can be applied")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanCreateOptimizedStyle)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that an optimized style can be created from a regular style")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanCreateOptimizedStyle_TargetPropertyPath)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that an optimized style can be created from a regular style using Setter.Target instead of Setter.Property")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanFaultInOptimizedStyleSetters)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that the setters of an optimized style can be read")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanReadUntouchedSettersOfSealedBasedOnStyle)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that first reading a sealed BasedOn-only style's setters preserves inherited values and sealing")
            TEST_METHOD_PROPERTY(L"Data:StyleOptimization", L"{false,true}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseRegularStyleWithOptimizedBasedOnStyle)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseOptimizedStyleWithRegularBasedOnStyle)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseOptimizedStyleWithRegularNestedBasedOnStyles)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseRegularStyleWithRegularBasedOnStyle)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetStyleWithStringValueOnComplexTypeWithoutTypeConverter)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetStyleWithStringValueOnCustomFontFamilyProperty)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseSingleStyleFromParentInlineResources)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseTwoStylesFromParentInlineResources)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseStyleNestedInStyle)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseStyleFromThemeResources)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseStyleFromMergedResources)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseStyleWithNestedTemplateVSM)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseTwoStylesWithNestedTemplateVSM)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseStyleWithDeepNestedTemplateVSM)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseStyleWithThemeResource)
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseStyleWithCustomResource)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanStyleResetPropertyOfDependencyObjectType)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleBasedOnSelfError)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a style based on itself causes a exception while loading, but does not cause a stack overflow.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleWithReferenceCycleError)
            // This test crashes if the element is added to the tree. Leave it in compat mode where the style is applied during CreationComplete.
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{OptimizeApplyStyles:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleBasedOnSameKey)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleBasedOnBuiltinStyleWithSameKey)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleBasedOnSameKeyBasedOnAnother)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleWithStaticResourceInTemplate)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithAutoLengthValue)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithEnumValue)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithCustomEnumValue)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithStaticResourceBinding)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithElementNameBinding)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithElementNameTwoWayBinding)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithSelfBinding)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithBinding)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleWithNestedResources)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleInVSM)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleInVSMWithNestedTemplate)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleInVSMWithNestedResources)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleInVSMWithNestedVSM)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCoreStyleSettersReleased)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCoreBasedOnStyleSettersReleased)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanFaultInUnsealedStyleAndAddSetter)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetNullStyleSetterValue)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetDefaultStyle)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies the style of a custom control with DefaultStyleKey set")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetDefaultStyleResourceUri)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies the style of a custom control with DefaultStyleResourceUri set")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ResourceManagerReportsUnresolvedMrtPropertyBagEntryForXUid)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies a missing MRT subtree or resource map preserves authored values, while an existing MRT subtree whose entries are not properties of the element fails the load naming the x:Uid")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ResourceManagerRejectsNonMrtPropertyBagUriForXUid)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies absolute x:Uid URIs that are not ms-resource URIs (ms-appx, http) fail the load with a parse error")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomObjectPropertyMarkupUsesStringSyntax)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies a numeric-looking literal assigned to a custom Object-typed XAML property remains a string on the direct text-parser route.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomCollectionPropertyAddsTypedItemsInOrder)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies a custom IVector<DependencyObject> property accepts supported XAML objects in source order and preserves them after idle.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomCollectionPropertyRejectsStringItem)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies a valid x:String object cannot be inserted into a custom IVector<DependencyObject> (parse error), while a valid item still loads into the same property afterwards.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomColorAndGridLengthPropertySettersApply)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies code-created Style Setters for app-registered attached properties of type Color and GridLength apply their values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomPropertyValueOfOtherTypeKeepsIdentityInObjectProperty)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verifies app-implemented IPropertyValue objects of PropertyType OtherType stored in an Object-typed attached property read back as the same object, and that a different object is a change while the same object is not.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultStyleResourceUriWithEmptyDefaultStyleKey)
            TEST_METHOD_PROPERTY(L"Description",
                L"Tests a custom control with a valid DefaultStyleResourceUri and an empty DefaultStyleKey")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultStyleResourceUriWithInvalidDefaultStyleKey)
            TEST_METHOD_PROPERTY(L"Description",
                L"Tests a custom control with a valid DefaultStyleResourceUri and an invalid DefaultStyleKey")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultStyleResourceUriWithoutStyleForKeyUsesGenericXaml)
            TEST_METHOD_PROPERTY(L"Description",
                L"Tests that a style in generic.xaml is used when the file of DefaultStyleResourceUri has no style for the DefaultStyleKey")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultStyleResourceUriStyleWinsOverGenericXaml)
            TEST_METHOD_PROPERTY(L"Description",
                L"Tests that a style in the file of DefaultStyleResourceUri is used even if generic.xaml has one for the same DefaultStyleKey")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultStyleResourceUriWithUnknownDefaultStyleKey)
            TEST_METHOD_PROPERTY(L"Description",
                L"Tests that a control gets no template when neither the file of DefaultStyleResourceUri nor generic.xaml has a style for the DefaultStyleKey")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageThemeResourceCustomTargetProperty)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PageThemeResourceCustomSourceObject)
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithUid)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithBadUidProperty)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleChangeWithThemeRefs)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StandardStylesTest1)
            TEST_METHOD_PROPERTY(L"Description",
                L"Jupiter Standard Styles Tests (Ported from legacy:StandardStylesP0)")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StandardStylesTest2)
            TEST_METHOD_PROPERTY(L"Description",
                L"Jupiter Standard Styles Tests (Ported from legacy:StandardStylesP0)")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyImplicitStyleInvalidation)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that implicit styles are properly invalidated for a subtree when a ResourceDictionary is added to the subtree root")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultStyleValueSurvivesExplicitStyleRemoval)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify through a weak reference that the default-style value's peer survives an explicit Style "
                L"override and is reused when the override is removed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterValuesStayDeferredWhileOverridden)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that notification does not realize an overridden setter, and its value is created and retained when needed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EffectiveStyleSetterReportsMissingResource)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that applying an effective setter reports a missing resource.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OverriddenStyleSetterReportsMissingResourceWhenExposed)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that an overridden setter reports a missing resource only when its local override is cleared.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EffectiveStyleSetterReportsConstructorFailure)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that applying an effective setter reports a constructor failure.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OverriddenStyleSetterReportsConstructorFailureWhenExposed)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that an overridden setter reports a constructor failure only when its local override is cleared.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EffectiveStyleSetterReportsBasedOnRealizationFailure)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that applying an effective setter reports a deferred realization failure from its BasedOn style.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DuplicateStyleSetterReportsRealizationFailure)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that duplicate setters report the effective setter's realization failure.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterFailureDoesNotSurviveOverriddenReapplication)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a failed ClearValue does not poison reapplication with an overridden setter or a later successful realization.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyImplicitStyleInvalidationInThemeDictionaries)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that implicit styles are properly invalidated for a subtree when a ResourceDictionary is added to the subtree root and its ThemeDictionaries contains an implicit style")
            TEST_METHOD_PROPERTY(L"Ignore", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithNullStaticResource)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a Style with a Setter whose value is a StaticResource resolving to 'null' works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterWithNullThemeResource)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a Style with a Setter whose value is a StaticResource resolving to 'null' works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySetterWithInvalidAttachedPropertyTargetDoesNotAV)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that a Style with a Setter whose Property/Target is an invalid attached property does not result in AV")
        END_TEST_METHOD()

    private:
        Microsoft::UI::Xaml::Controls::Canvas^ m_rootCanvas;

        void TestStyleForCustomControl(bool isExplicit);
        void TestStyleForMultipleCustomControls(bool isExplicit);
        void TestStyleForMultipleDifferentControls(bool isExplicit);
        void TestStyleForCustomUserControl(bool isExplicit);
        void TestControlTemplateStyleFromStaticResource(bool isExplicit);
        void TestControlTemplateStyleDirect(bool isExplicit);
        void TestCanUseStyleWithNestedTemplateVSM(bool isExplicit);
        void TestCanUseStyleWithDeepNestedTemplateVSM(bool isExplicit);
        void TestCanCreateOptimizedStyle(bool useSetterTarget);
        void TestStyleSetterFailure(bool overridden, bool throwingConstructor);
    };
} } } } } }
