// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "DefaultValueConverterIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace
{
    template <typename TFunc>
    HRESULT CaptureHResult(TFunc&& func)
    {
        try
        {
            func();
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
        return S_OK;
    }

    Platform::Object^ Str(const wchar_t* value)
    {
        return ref new Platform::String(value);
    }

    void VerifyText(Platform::String^ expected, Platform::String^ actual)
    {
        VERIFY_ARE_EQUAL(expected, actual);
    }

    // Converts the value with XamlBindingHelper.ConvertValue and returns the result unboxed as T,
    // after checking that the result is a property value of the requested type.
    template <typename T>
    T ConvertTo(Platform::Object^ value, wf::PropertyType expectedType)
    {
        auto result = xaml_markup::XamlBindingHelper::ConvertValue(T::typeid, value);
        auto propertyValue = dynamic_cast<wf::IPropertyValue^>(result);
        VERIFY_IS_NOT_NULL(propertyValue);
        if (propertyValue == nullptr)
        {
            return T();
        }
        VERIFY_ARE_EQUAL(static_cast<int>(expectedType), static_cast<int>(propertyValue->Type));
        if (propertyValue->Type != expectedType)
        {
            return T();
        }
        return safe_cast<T>(result);
    }

    Platform::String^ ConvertToText(Platform::Object^ value)
    {
        auto result = xaml_markup::XamlBindingHelper::ConvertValue(Platform::String::typeid, value);
        auto propertyValue = dynamic_cast<wf::IPropertyValue^>(result);
        VERIFY_IS_NOT_NULL(propertyValue);
        if (propertyValue == nullptr || propertyValue->Type != wf::PropertyType::String)
        {
            return nullptr;
        }
        return propertyValue->GetString();
    }

    xaml_data::Binding^ MakeExplicitTwoWayBinding(Platform::Object^ source, const wchar_t* path)
    {
        auto binding = ref new xaml_data::Binding();
        binding->Source = source;
        binding->Path = ref new xaml::PropertyPath(ref new Platform::String(path));
        binding->Mode = xaml_data::BindingMode::TwoWay;
        binding->UpdateSourceTrigger = xaml_data::UpdateSourceTrigger::Explicit;
        return binding;
    }

    // Pushes the target value to the source and checks that the binding is still attached afterwards.
    void UpdateSourceAndVerifyAttached(xaml::FrameworkElement^ target, xaml::DependencyProperty^ property)
    {
        auto expression = target->GetBindingExpression(property);
        VERIFY_IS_NOT_NULL(expression);
        if (expression == nullptr)
        {
            return;
        }
        VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { expression->UpdateSource(); }));
        VERIFY_IS_NOT_NULL(target->GetBindingExpression(property));
    }

    bool Contains(Platform::String^ text, const wchar_t* part)
    {
        return text != nullptr && std::wstring(text->Data()).find(part) != std::wstring::npos;
    }

    bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
    {
        if (first == nullptr || second == nullptr)
        {
            return first == nullptr && second == nullptr;
        }
        Microsoft::WRL::ComPtr<IUnknown> firstUnknown;
        Microsoft::WRL::ComPtr<IUnknown> secondUnknown;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown)));
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown)));
        return firstUnknown.Get() == secondUnknown.Get();
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace DataBinding {

    bool DefaultValueConverterIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool DefaultValueConverterIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool DefaultValueConverterIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void DefaultValueConverterIntegrationTests::ConvertValueConvertsBetweenNumericTypes()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"Every numeric source type converts to the same Double value.");
            Platform::Object^ char16Value = L'A';
            Platform::Object^ int16Value = static_cast<int16>(-7);
            Platform::Object^ uint16Value = static_cast<uint16>(65535);
            Platform::Object^ uint32Value = 4000000000u;
            Platform::Object^ int64Value = static_cast<int64>(-5000000000LL);
            Platform::Object^ uint64Value = static_cast<uint64>(9000000000ULL);
            Platform::Object^ floatValue = 1.5f;
            const std::vector<std::pair<Platform::Object^, double>> toDouble =
            {
                { char16Value, 65.0 },
                { int16Value, -7.0 },
                { uint16Value, 65535.0 },
                { uint32Value, 4000000000.0 },
                { int64Value, -5000000000.0 },
                { uint64Value, 9000000000.0 },
                { floatValue, 1.5 },
            };
            for (const auto& entry : toDouble)
            {
                VERIFY_ARE_EQUAL(entry.second, ConvertTo<double>(entry.first, wf::PropertyType::Double));
            }

            LOG_OUTPUT(L"A Double converts to each numeric type, truncating toward zero.");
            Platform::Object^ sixtyFive = 65.0;
            Platform::Object^ negativeThreePointNine = -3.9;
            Platform::Object^ threePointNine = 3.9;
            Platform::Object^ maxUInt16 = 65535.0;
            Platform::Object^ negativeFiveBillion = -5000000000.0;
            Platform::Object^ nineBillion = 9000000000.0;
            Platform::Object^ onePointFive = 1.5;
            VERIFY_ARE_EQUAL(static_cast<int>(L'A'), static_cast<int>(ConvertTo<wchar_t>(sixtyFive, wf::PropertyType::Char16)));
            VERIFY_ARE_EQUAL(-3, static_cast<int>(ConvertTo<int16>(negativeThreePointNine, wf::PropertyType::Int16)));
            VERIFY_ARE_EQUAL(65535, static_cast<int>(ConvertTo<uint16>(maxUInt16, wf::PropertyType::UInt16)));
            VERIFY_ARE_EQUAL(-3, ConvertTo<int32>(negativeThreePointNine, wf::PropertyType::Int32));
            VERIFY_ARE_EQUAL(3u, ConvertTo<uint32>(threePointNine, wf::PropertyType::UInt32));
            VERIFY_ARE_EQUAL(static_cast<int64>(-5000000000LL), ConvertTo<int64>(negativeFiveBillion, wf::PropertyType::Int64));
            VERIFY_ARE_EQUAL(static_cast<uint64>(9000000000ULL), ConvertTo<uint64>(nineBillion, wf::PropertyType::UInt64));
            VERIFY_ARE_EQUAL(1.5f, ConvertTo<float>(onePointFive, wf::PropertyType::Single));
        });
    }

    void DefaultValueConverterIntegrationTests::ConvertValueFormatsNumbersAsStringsAndParsesChar16()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"Boundary values of each numeric type are formatted in full.");
            Platform::Object^ minInt16 = static_cast<int16>(INT16_MIN);
            Platform::Object^ maxUInt16 = static_cast<uint16>(UINT16_MAX);
            Platform::Object^ maxUInt32 = static_cast<uint32>(UINT32_MAX);
            Platform::Object^ minInt64 = static_cast<int64>(INT64_MIN);
            Platform::Object^ maxUInt64 = static_cast<uint64>(UINT64_MAX);
            Platform::Object^ onePointFive = 1.5f;
            Platform::Object^ letter = L'Z';
            VerifyText(L"-32768", ConvertToText(minInt16));
            VerifyText(L"65535", ConvertToText(maxUInt16));
            VerifyText(L"4294967295", ConvertToText(maxUInt32));
            VerifyText(L"-9223372036854775808", ConvertToText(minInt64));
            VerifyText(L"18446744073709551615", ConvertToText(maxUInt64));
            VerifyText(L"1.5", ConvertToText(onePointFive));
            VerifyText(L"Z", ConvertToText(letter));

            LOG_OUTPUT(L"Strings parse back to Char16 and UInt64.");
            VERIFY_ARE_EQUAL(static_cast<int>(L'Q'), static_cast<int>(ConvertTo<wchar_t>(Str(L"Q"), wf::PropertyType::Char16)));
            VERIFY_ARE_EQUAL(static_cast<uint64>(UINT64_MAX), ConvertTo<uint64>(Str(L"18446744073709551615"), wf::PropertyType::UInt64));
        });
    }

    void DefaultValueConverterIntegrationTests::TwoWayBindingKeepsSourceWhenConvertBackIsUnsupported()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            DisableErrorReportingScopeGuard errorGuard;

            LOG_OUTPUT(L"String source, Uri target.");
            auto uriText = ref new xaml_controls::TextBlock();
            uriText->Text = L"http://a.example/";
            auto link = ref new xaml_controls::HyperlinkButton();
            link->SetBinding(xaml_controls::HyperlinkButton::NavigateUriProperty, MakeExplicitTwoWayBinding(uriText, L"Text"));
            VERIFY_IS_NOT_NULL(link->NavigateUri);
            if (link->NavigateUri != nullptr)
            {
                VerifyText(L"http://a.example/", link->NavigateUri->AbsoluteUri);
                link->NavigateUri = ref new wf::Uri(L"http://b.example/");
                UpdateSourceAndVerifyAttached(link, xaml_controls::HyperlinkButton::NavigateUriProperty);
                VerifyText(L"http://a.example/", uriText->Text);
                VerifyText(L"http://b.example/", link->NavigateUri->AbsoluteUri);
            }

            LOG_OUTPUT(L"Uri source, String target.");
            auto uriSource = ref new xaml_controls::HyperlinkButton();
            uriSource->NavigateUri = ref new wf::Uri(L"http://c.example/path");
            auto uriDisplay = ref new xaml_controls::TextBlock();
            uriDisplay->SetBinding(xaml_controls::TextBlock::TextProperty, MakeExplicitTwoWayBinding(uriSource, L"NavigateUri"));
            VerifyText(L"http://c.example/path", uriDisplay->Text);
            uriDisplay->Text = L"not a uri";
            UpdateSourceAndVerifyAttached(uriDisplay, xaml_controls::TextBlock::TextProperty);
            VerifyText(L"http://c.example/path", uriSource->NavigateUri->AbsoluteUri);
            VerifyText(L"not a uri", uriDisplay->Text);

            LOG_OUTPUT(L"Uri source, ImageSource target.");
            auto imageUriSource = ref new xaml_controls::HyperlinkButton();
            imageUriSource->NavigateUri = ref new wf::Uri(L"ms-appx:///missing.png");
            auto image = ref new xaml_controls::Image();
            image->SetBinding(xaml_controls::Image::SourceProperty, MakeExplicitTwoWayBinding(imageUriSource, L"NavigateUri"));
            auto bitmap = dynamic_cast<xaml_media::Imaging::BitmapImage^>(image->Source);
            VERIFY_IS_NOT_NULL(bitmap);
            if (bitmap != nullptr)
            {
                VERIFY_IS_NOT_NULL(bitmap->UriSource);
                if (bitmap->UriSource != nullptr)
                {
                    VerifyText(L"ms-appx:///missing.png", bitmap->UriSource->AbsoluteUri);
                }
            }
            auto replacement = ref new xaml_media::Imaging::BitmapImage();
            image->Source = replacement;
            UpdateSourceAndVerifyAttached(image, xaml_controls::Image::SourceProperty);
            VerifyText(L"ms-appx:///missing.png", imageUriSource->NavigateUri->AbsoluteUri);
            VERIFY_IS_TRUE(IsSameObject(image->Source, replacement));

            LOG_OUTPUT(L"String source, enum target.");
            auto visibilityText = ref new xaml_controls::TextBlock();
            visibilityText->Text = L"Collapsed";
            auto border = ref new xaml_controls::Border();
            border->SetBinding(xaml::UIElement::VisibilityProperty, MakeExplicitTwoWayBinding(visibilityText, L"Text"));
            VERIFY_IS_TRUE(border->Visibility == xaml::Visibility::Collapsed);
            border->Visibility = xaml::Visibility::Visible;
            UpdateSourceAndVerifyAttached(border, xaml::UIElement::VisibilityProperty);
            VerifyText(L"Collapsed", visibilityText->Text);
            VERIFY_IS_TRUE(border->Visibility == xaml::Visibility::Visible);

            LOG_OUTPUT(L"Boolean source, String target.");
            auto toggle = ref new xaml_controls::ToggleSwitch();
            toggle->IsOn = false;
            auto toggleText = ref new xaml_controls::TextBlock();
            toggleText->SetBinding(xaml_controls::TextBlock::TextProperty, MakeExplicitTwoWayBinding(toggle, L"IsOn"));
            LOG_OUTPUT(L"Boolean displayed as '%s'.", toggleText->Text->Data());
            VERIFY_IS_FALSE(toggleText->Text->IsEmpty());
            toggleText->Text = L"True";
            UpdateSourceAndVerifyAttached(toggleText, xaml_controls::TextBlock::TextProperty);
            VERIFY_IS_FALSE(toggle->IsOn);
            VerifyText(L"True", toggleText->Text);
        });
    }

    void DefaultValueConverterIntegrationTests::NavigationStateRejectsUnsupportedParameterType()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Frame^ frame = nullptr;
        wxaml_interop::TypeName pageType = { L"Microsoft.UI.Xaml.Controls.Page", wxaml_interop::TypeKind::Primitive };

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            frame->Navigate(pageType, Str(L"s"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A string parameter is serialized.");
            auto state = frame->GetNavigationState();
            VERIFY_IS_TRUE(Contains(state, L",12,1,s,"));
            Platform::Object^ point = wf::Point(1, 2);
            frame->Navigate(pageType, point);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            LOG_OUTPUT(L"A Point parameter on the current entry cannot be serialized.");
            VERIFY_ARE_EQUAL(1, frame->BackStackDepth);
            VERIFY_IS_TRUE(frame->Content != nullptr);
            VERIFY_ARE_EQUAL(E_FAIL, CaptureHResult([&]() { frame->GetNavigationState(); }));
            VERIFY_ARE_EQUAL(1, frame->BackStackDepth);
            frame->GoBack();
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            LOG_OUTPUT(L"It still cannot be serialized from the forward stack.");
            VERIFY_ARE_EQUAL(1u, frame->ForwardStack->Size);
            VERIFY_ARE_EQUAL(E_FAIL, CaptureHResult([&]() { frame->GetNavigationState(); }));
            frame->Navigate(pageType, Str(L"t"));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Once the Point entry is gone the history serializes again.");
            VERIFY_ARE_EQUAL(0u, frame->ForwardStack->Size);
            auto state = frame->GetNavigationState();
            LOG_OUTPUT(L"Navigation state: %s", state->Data());
            VERIFY_IS_TRUE(Contains(state, L",12,1,s,"));
            VERIFY_IS_TRUE(Contains(state, L",12,1,t,"));
            VERIFY_IS_TRUE(std::wstring(state->Data()).rfind(L"1,2,1,", 0) == 0);
        });
    }

    } }
} } } }
