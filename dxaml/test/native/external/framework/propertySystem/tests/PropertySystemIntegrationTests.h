// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    class PropertySystemIntegrationTests
    {
    public:
        BEGIN_TEST_CLASS(PropertySystemIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Method") 
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(DefaultValues)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that DPs return the right default value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetAndGetValueDoesntLeak)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that we can set and get a value without causing a leak.")
        END_TEST_METHOD()

        TEST_METHOD(SparseValuesSurviveEnterLeaveAndThemeChanges)

        BEGIN_TEST_METHOD(SetAndGetPropertyPath)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify we can set and then get a PropertyPath object in a custom DP.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnboxMatrix3D)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetterTypeMismatchDoesNotUpdateProperty)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify setting an invalid setter value does not update the property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ObjectIdentity)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that calling SetValue() preserves object identity for properties of type Object.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetAndGetWithDifferentTypes)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that we can call SetValue()/GetValue() for a variety of property types.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ClearValue)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that ClearValue() reverts the effective value to the default value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomDPsGetNotifiedForChangesOnly)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that custom DPs only get notified about changes when the value really changed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TransformsCoerceNaNValues)
            TEST_METHOD_PROPERTY(L"Description",
                L"Verify that transforms coerce NaN values into zero values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsSourceReentrancy)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EmptyStringOnTextBlockCreatesOneRun)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FrameworkPeerReferenceFromStyleGetsProtectionFromTargetObject)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyPropertyChangedFiresBeforeSelectionChangedEvent)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyPropertyChangedFiresForCustomDPs)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyPropertyChangedFiresSynchronously)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DependencyPropertyChangedFiresForCustomDPsWhenValueChanged)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemPropertiesReentrancy)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SparseBoolPropertyConvertsStringsToBooleans)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SparseIntPropertyConvertsStringsToInts)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanAssignIntTypesToInt32)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSupportInt64CustomDependencyProperty)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomDependencyPropertyWithEmptyTypeNameDoesNotBreakOtherProperties)
            TEST_METHOD_PROPERTY(L"Description", L"A custom DP registered with an empty TypeName (what C# passes for typeof(Uri[])) is treated as Object and does not break other DPs.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseCustomDependencyPropertyWithBadDefaultValue)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanUseCustomInterfaceDependencyProperty)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanBoxAndUnBoxDateTime)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanRegisterDependencyPropertiesWithObjectOwner)
            TEST_METHOD_PROPERTY(L"Description",
                L"Validates that the parser can set dependency properties registered with Object as the owner type.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SupportsWeakRefDependencyProperties)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetFloatPropertyToThicknessThemeResource)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanOverwriteValueOfResourceDictionaryWithExplicitKey)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ImageSourceDoesNotReturnStaleValue)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ThemeExpressionEvaluationDoesNotOverwriteBaseValueSource)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NewStyleClearsThemeResourceExpression)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GradientColorPropertyConvertsStringsToColor)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThreadException_DependencyObject)
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"OneCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP") // Uses multiple UWP views
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThreadException_MultiParentShareableDO)
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"OneCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP") // Uses multiple UWP views
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThreadException_ShareableDO)
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP") // Uses multiple UWP views
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThreadException_NoParentShareableDO)
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP") // Uses multiple UWP views
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThreadException_DataBinding)
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"OneCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP") // Uses multiple UWP views
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThreadException_ContentControlContent)
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP") // Uses multiple UWP views
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyThreadException_CustomDependencyProperty)
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"UAP") // Uses multiple UWP views
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetNullableProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Verify that we can set a value on a nullable property.")
            TEST_METHOD_PROPERTY(L"Ignore", L"TRUE") // Failed to create a 'Windows.Foundation.IReference`1<Double>' from the text '5'
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TestStyleSelector)
            TEST_METHOD_PROPERTY(L"Description",
                L"Jupiter ObjectLifetimetests (Ported from Legacy:Lifetime_Managed_UnreferencedObjectTests)")
        END_TEST_METHOD()

        TEST_METHOD(CompactEnumConversion)

        BEGIN_TEST_METHOD(RectHelperFactoryMethodsValidateAndNormalize)
            TEST_METHOD_PROPERTY(L"Description", L"Validates RectHelper.FromCoordinatesAndDimensions/FromPoints/FromLocationAndSize results, argument validation and point normalization.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RectHelperEdgeAccessorsHandleEmptyAndZeroSizedRects)
            TEST_METHOD_PROPERTY(L"Description", L"Validates RectHelper.GetLeft/GetTop/GetRight/GetBottom for regular, zero-sized, negative-height and empty rects.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RectHelperEqualsAndUnionWithPoint)
            TEST_METHOD_PROPERTY(L"Description", L"Validates RectHelper.Equals field-by-field and empty semantics, and RectHelper.UnionWithPoint on every side of a rect.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RectHelperDipsRectToPhysicalRectScalesEveryField)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the private IRectHelperStaticsPrivate.DipsRectToPhysicalRect scales every field of the rect by the same positive scale, including a known test rasterization scale of 1.5.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlBoxedStructRejectsScalarAndArrayPropertyValueGetters)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that struct values boxed by XAML (Thickness, CornerRadius) report OtherType, are not numeric scalars and reject every scalar/array IPropertyValue getter with E_NOTIMPL.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlBoxedEnumReportsNumericScalarAndUInt32Value)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that enum values boxed by XAML report IsNumericScalar and return their value through GetInt32 and GetUInt32.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EnumPropertyAcceptsInt32AndUInt32Boxes)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an enum-typed core property accepts boxed Int32 and UInt32 values and maps them to the enum value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlBoxedValuesListTheirInterfacesFromGetIids)
            TEST_METHOD_PROPERTY(L"Description", L"Validates IInspectable::GetIids on XAML-created struct and enum boxes and on the RectHelper activation factory: the list contains the implemented public interfaces and each listed interface can be queried.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlBoxedDoubleOnInt32PropertyIsConvertedAndBooleanIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an Int32-typed core property accepts a boxed Double and rejects a boxed Boolean without changing its value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetPropertyFromSingleAndInt32ConvertToTypedPropertyStorage)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlBindingHelper.SetPropertyFromSingle/Int32/UInt32 convert the value to Boolean, enum, Int32, Rect, CornerRadius, Color and Double properties.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetPropertyFromDoubleAndTimeSpanConvertToTypedPropertyStorage)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlBindingHelper.SetPropertyFromDouble treats the value as seconds on time-typed properties and converts it on enum and GridLength properties, and that SetPropertyFromTimeSpan stores the tick count on numeric, enum and GridLength properties.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetPropertyFromBooleanConvertsToEnumAndInt32Properties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlBindingHelper.SetPropertyFromBoolean maps true/false to 1/0 on enum and Int32 properties.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetPropertyWithMismatchedValueOrOwnerTypeFailsAndKeepsValue)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that setting a value of an unconvertible type, or reading/writing a property of an unrelated owner type, fails with the expected HRESULT and leaves the property values unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StyleSetterValuesOfOtherTypesConvertToTargetProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Style setter enum values are converted to Int32, Boolean and enum target properties, and that unconvertible setter values leave the property unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetValueNullOnValueTypePropertiesKeepsPreviousValue)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that SetValue(null) on Point, Size and CornerRadius properties keeps the previous value, that a null Duration reads back as Automatic and setting it to null again raises no change notification, that a Setter for Duration with a null value reports a null Value, and that setting ControlTemplate.TargetType to a TypeName without a name clears the target type.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlStructValueObjectsUnboxThroughResourcesAndTypedProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that struct values created by XAML markup (ArcSegment.Size attribute, Matrix/Rect/Size resources) read back with their parsed values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlThemeResourceOfOtherTypeIsConvertedOrRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Double ThemeResource on a Thickness property is applied to every side, and that a ThemeResource whose value cannot be converted to the target property type (including a Brush on Thickness, CornerRadius and String properties) fails XamlReader.Load with E_XAMLPARSEFAILED.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SetValueWithUnsetValueClearsAndAssociatedBindingExpressionIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that SetValue(UnsetValue) behaves like ClearValue, and that a binding expression that is already attached cannot be set as the value of another property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CustomObjectPropertyComparesInt64AndUInt64BoxesByValue)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a custom Object property only reports a change when a new Int64 or UInt64 box holds a different value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LayoutPropertySettersRejectOutOfRangeValues)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that out-of-range Width/Height/Min/Max, FontSize, Grid.Row/Column, BorderThickness/Padding and CornerRadius values fail with E_INVALIDARG and keep the previous value, while boundary values are accepted.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultTextForegroundBrushRejectsModification)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the shared default text foreground brush cannot be modified, and that assigning a new Foreground brush still works.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReadLocalValueOnTemplateBoundTemplatePartIsNotUnset)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ReadLocalValue on a template part reports a TemplateBinding-bound property as locally set, a literal value as that value, and a never-set property as UnsetValue.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TypographyInheritanceFollowsAncestorChangesAndRemoval)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an inherited Typography value comes from the closest ancestor that sets it, and reverts to the default when the element is removed from that ancestor.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FieldPropertiesHandleNullClearAndMismatchedObjects)
            TEST_METHOD_PROPERTY(L"Description", L"Validates null/ClearValue on field-backed String and time-value properties, and that a mismatched or already-parented object value is rejected without changing the property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LocalThemeResourceNewerThanAnimatedValueSurvivesAnimationStop)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an animated Background replaces a local ThemeResource Background, and that after a Style setting Background is applied while the animation holds and the Storyboard is then stopped, Background is the local ThemeResource brush and still a local value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReadLocalValueOfAnimatedTimeSpanPropertyReturnsLocalThemeResourceValue)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a String ThemeResource sets TimePicker.Time, that an ObjectAnimationUsingKeyFrames overrides it, and that ReadLocalValue during the animation returns the local ThemeResource time.")
        END_TEST_METHOD()
    };

    ref class MyItemTemplateSelector : public Microsoft::UI::Xaml::Controls::DataTemplateSelector
    {

    };

    ref class MyItemContainerStyleSelector : public Microsoft::UI::Xaml::Controls::StyleSelector
    {

    };

    ref class CustomDataObject sealed
    {
    public:

        CustomDataObject(bool flag)
        {
            Flag = flag;
        }

        property bool Flag;
    };

    ref class CustomStyleSelector : public Microsoft::UI::Xaml::Controls::StyleSelector
    {
    public:
        Microsoft::UI::Xaml::Style^ SelectStyleCore(Platform::Object^ item, DependencyObject^ container) override
        {
            Microsoft::UI::Xaml::FrameworkElement^ element = safe_cast<Microsoft::UI::Xaml::FrameworkElement^>(container);
            CustomDataObject^ dataObj = safe_cast<CustomDataObject^>(item);

            if (element != nullptr && dataObj != nullptr)
            {
                Microsoft::UI::Xaml::Media::Brush^ brush = dataObj->Flag ?
                    ref new Microsoft::UI::Xaml::Media::SolidColorBrush(Microsoft::UI::Colors::LimeGreen) :
                    ref new Microsoft::UI::Xaml::Media::SolidColorBrush(Microsoft::UI::Colors::Red);

                Microsoft::UI::Xaml::Style^ style = ref new Microsoft::UI::Xaml::Style();
                style->TargetType = Microsoft::UI::Xaml::Controls::ListViewItem::typeid;

                Setter^ bgSetter = ref new Setter();
                bgSetter->Property = Microsoft::UI::Xaml::Controls::ListViewItem::BackgroundProperty;
                bgSetter->Value = brush;

                style->Setters->Append(bgSetter);

                return style;
            }

            return nullptr;
        }
    };

} } } } } }
