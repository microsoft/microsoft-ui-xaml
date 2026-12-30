// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "NullablePropertiesButton.h"

using namespace Tests::Native::External::Framework;
using namespace Microsoft::UI::Xaml;

DependencyProperty^ NullablePropertiesButton::s_nullableDoubleProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableBooleanProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableInt32Property = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableUInt32Property = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableInt64Property = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableSingleProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableTimeSpanProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableDateTimeProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullablePointProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableSizeProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableRectProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableColorProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableFontWeightProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableDurationProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableCornerRadiusProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableThicknessProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableGridLengthProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableKeyTimeProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableRepeatBehaviorProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_NullableVisibilityProperty = nullptr;
DependencyProperty^ NullablePropertiesButton::s_PlainGridLengthProperty = nullptr;

/*static*/ void NullablePropertiesButton::InitDPs()
{
    s_nullableDoubleProperty =
        Microsoft::UI::Xaml::DependencyProperty::Register(
            "NullableDouble",
            Platform::IBox<double>::typeid,
            NullablePropertiesButton::typeid,
            nullptr);

#define REGISTER_NULLABLE_PROPERTY(type, name) \
    s_##name##Property = DependencyProperty::Register(#name, Platform::IBox<type>::typeid, NullablePropertiesButton::typeid, nullptr);

    REGISTER_NULLABLE_PROPERTY(bool, NullableBoolean)
    REGISTER_NULLABLE_PROPERTY(int, NullableInt32)
    REGISTER_NULLABLE_PROPERTY(unsigned int, NullableUInt32)
    REGISTER_NULLABLE_PROPERTY(int64, NullableInt64)
    REGISTER_NULLABLE_PROPERTY(float, NullableSingle)
    REGISTER_NULLABLE_PROPERTY(::Windows::Foundation::TimeSpan, NullableTimeSpan)
    REGISTER_NULLABLE_PROPERTY(::Windows::Foundation::DateTime, NullableDateTime)
    REGISTER_NULLABLE_PROPERTY(::Windows::Foundation::Point, NullablePoint)
    REGISTER_NULLABLE_PROPERTY(::Windows::Foundation::Size, NullableSize)
    REGISTER_NULLABLE_PROPERTY(::Windows::Foundation::Rect, NullableRect)
    REGISTER_NULLABLE_PROPERTY(::Windows::UI::Color, NullableColor)
    REGISTER_NULLABLE_PROPERTY(::Windows::UI::Text::FontWeight, NullableFontWeight)
    REGISTER_NULLABLE_PROPERTY(Microsoft::UI::Xaml::Duration, NullableDuration)
    REGISTER_NULLABLE_PROPERTY(Microsoft::UI::Xaml::CornerRadius, NullableCornerRadius)
    REGISTER_NULLABLE_PROPERTY(Microsoft::UI::Xaml::Thickness, NullableThickness)
    REGISTER_NULLABLE_PROPERTY(Microsoft::UI::Xaml::GridLength, NullableGridLength)
    REGISTER_NULLABLE_PROPERTY(Microsoft::UI::Xaml::Media::Animation::KeyTime, NullableKeyTime)
    REGISTER_NULLABLE_PROPERTY(Microsoft::UI::Xaml::Media::Animation::RepeatBehavior, NullableRepeatBehavior)
    REGISTER_NULLABLE_PROPERTY(Microsoft::UI::Xaml::Visibility, NullableVisibility)

#undef REGISTER_NULLABLE_PROPERTY

    s_PlainGridLengthProperty = DependencyProperty::Register(
        "PlainGridLength",
        Microsoft::UI::Xaml::GridLength::typeid,
        NullablePropertiesButton::typeid,
        nullptr);
}

/*static*/ void NullablePropertiesButton::ResetDPs()
{
    s_nullableDoubleProperty = nullptr;
    s_NullableBooleanProperty = nullptr;
    s_NullableInt32Property = nullptr;
    s_NullableUInt32Property = nullptr;
    s_NullableInt64Property = nullptr;
    s_NullableSingleProperty = nullptr;
    s_NullableTimeSpanProperty = nullptr;
    s_NullableDateTimeProperty = nullptr;
    s_NullablePointProperty = nullptr;
    s_NullableSizeProperty = nullptr;
    s_NullableRectProperty = nullptr;
    s_NullableColorProperty = nullptr;
    s_NullableFontWeightProperty = nullptr;
    s_NullableDurationProperty = nullptr;
    s_NullableCornerRadiusProperty = nullptr;
    s_NullableThicknessProperty = nullptr;
    s_NullableGridLengthProperty = nullptr;
    s_NullableKeyTimeProperty = nullptr;
    s_NullableRepeatBehaviorProperty = nullptr;
    s_NullableVisibilityProperty = nullptr;
    s_PlainGridLengthProperty = nullptr;
}