// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Declares a nullable (IBox<T>) dependency property whose XAML attribute values stay strings until they are read.
#define NULLABLE_PROPERTIES_BUTTON_PROPERTY(type, name) \
        property Platform::IBox<type>^ name \
        { \
            Platform::IBox<type>^ get() { return (Platform::IBox<type>^)GetValue(s_##name##Property); } \
            void set(Platform::IBox<type>^ value) { SetValue(s_##name##Property, value); } \
        } \
        static property Microsoft::UI::Xaml::DependencyProperty^ name##Property \
        { \
            Microsoft::UI::Xaml::DependencyProperty^ get() { return s_##name##Property; } \
        }

namespace Tests { namespace Native { namespace External { namespace Framework {

    [Microsoft::UI::Xaml::Data::Bindable]
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    public ref class NullablePropertiesButton sealed
        : public Microsoft::UI::Xaml::Controls::Button
    {
    internal:
        static void InitDPs();
        static void ResetDPs();

    public:
        property Platform::IBox<double>^ NullableDouble
        {
            Platform::IBox<double>^ get() { return (Platform::IBox<double>^)GetValue(s_nullableDoubleProperty); }
            void set(Platform::IBox<double>^ value) { SetValue(s_nullableDoubleProperty, value); }
        }

        NULLABLE_PROPERTIES_BUTTON_PROPERTY(bool, NullableBoolean)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(int, NullableInt32)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(unsigned int, NullableUInt32)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(int64, NullableInt64)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(float, NullableSingle)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(::Windows::Foundation::TimeSpan, NullableTimeSpan)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(::Windows::Foundation::DateTime, NullableDateTime)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(::Windows::Foundation::Point, NullablePoint)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(::Windows::Foundation::Size, NullableSize)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(::Windows::Foundation::Rect, NullableRect)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(::Windows::UI::Color, NullableColor)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(::Windows::UI::Text::FontWeight, NullableFontWeight)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(Microsoft::UI::Xaml::Duration, NullableDuration)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(Microsoft::UI::Xaml::CornerRadius, NullableCornerRadius)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(Microsoft::UI::Xaml::Thickness, NullableThickness)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(Microsoft::UI::Xaml::GridLength, NullableGridLength)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(Microsoft::UI::Xaml::Media::Animation::KeyTime, NullableKeyTime)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(Microsoft::UI::Xaml::Media::Animation::RepeatBehavior, NullableRepeatBehavior)
        NULLABLE_PROPERTIES_BUTTON_PROPERTY(Microsoft::UI::Xaml::Visibility, NullableVisibility)

        // A non-nullable GridLength property, set from markup.
        property Microsoft::UI::Xaml::GridLength PlainGridLength
        {
            Microsoft::UI::Xaml::GridLength get() { return (Microsoft::UI::Xaml::GridLength)GetValue(s_PlainGridLengthProperty); }
            void set(Microsoft::UI::Xaml::GridLength value) { SetValue(s_PlainGridLengthProperty, value); }
        }
        static property Microsoft::UI::Xaml::DependencyProperty^ PlainGridLengthProperty
        {
            Microsoft::UI::Xaml::DependencyProperty^ get() { return s_PlainGridLengthProperty; }
        }

    private:
        static Microsoft::UI::Xaml::DependencyProperty^ s_nullableDoubleProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableBooleanProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableInt32Property;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableUInt32Property;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableInt64Property;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableSingleProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableTimeSpanProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableDateTimeProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullablePointProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableSizeProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableRectProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableColorProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableFontWeightProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableDurationProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableCornerRadiusProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableThicknessProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableGridLengthProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableKeyTimeProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableRepeatBehaviorProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_NullableVisibilityProperty;
        static Microsoft::UI::Xaml::DependencyProperty^ s_PlainGridLengthProperty;
    };

} } } }