// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ValueBoxerCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <XamlMetadataProviderOverrider.h>
#include <collection.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "NullablePropertiesButton.h"
#include "CustomTypes.XamlTypeInfo.g.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace mux = ::Microsoft::UI::Xaml;
namespace xc = ::Microsoft::UI::Xaml::Controls;
namespace xm = ::Microsoft::UI::Xaml::Media;
namespace xm3d = ::Microsoft::UI::Xaml::Media::Media3D;
namespace xma = ::Microsoft::UI::Xaml::Media::Animation;
namespace wfx = ::Windows::Foundation;
namespace wxi = ::Windows::UI::Xaml::Interop;

namespace ValueBoxerCoverageTestTypes
{
    // A control whose DefaultStyleKey is a type name with an assembly part but no version part.
    ref class UnresolvedDefaultStyleKeyControl sealed : public xc::Control
    {
    public:
        UnresolvedDefaultStyleKeyControl()
        {
            wxi::TypeName key;
            key.Name = L"ValueBoxerCoverage.UnknownControl, UnknownAssembly";
            key.Kind = wxi::TypeKind::Custom;
            DefaultStyleKey = key;
        }
    };
}

namespace {

    const wchar_t c_xmlns[] =
        L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
        L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ";

    // Runs a call that may throw and returns its HRESULT (S_OK when it did not throw).
    template <typename Func>
    HRESULT VbCapture(Func&& func)
    {
        try
        {
            func();
            return S_OK;
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
    }

    Platform::Object^ VbLoad(const std::wstring& markup)
    {
        return mux::Markup::XamlReader::Load(ref new Platform::String(markup.c_str()));
    }

    Platform::Object^ VbConvert(wxi::TypeName type, const wchar_t* text)
    {
        return mux::Markup::XamlBindingHelper::ConvertValue(type, ref new Platform::String(text));
    }

    template <typename T>
    T VbUnbox(Platform::Object^ value)
    {
        return safe_cast<Platform::IBox<T>^>(value)->Value;
    }

    struct VbResult
    {
        std::wstring name;
        HRESULT setHr = E_PENDING;
        HRESULT readHr = E_PENDING;
        bool valueMatches = false;
    };

    void VbLogResults(const std::vector<VbResult>& results)
    {
        for (const auto& r : results)
        {
            LOG_OUTPUT(L"%s: set=0x%08x read=0x%08x matches=%d", r.name.c_str(), r.setHr, r.readHr, r.valueMatches ? 1 : 0);
        }
    }

    const VbResult* VbFind(const std::vector<VbResult>& results, const wchar_t* name)
    {
        for (const auto& r : results)
        {
            if (r.name == name)
            {
                return &r;
            }
        }
        return nullptr;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace PropertySystem {

    using namespace ::Tests::Native::External::Framework;

    bool ValueBoxerCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ValueBoxerCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ValueBoxerCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ValueBoxerCoverageIntegrationTests::VerifyNullableCustomPropertiesReadMarkupText()
    {
        TestCleanupWrapper cleanup;

        struct MarkupCase
        {
            const wchar_t* name;
            const wchar_t* attribute;
            std::function<mux::DependencyProperty^()> property;
            std::function<bool(Platform::Object^)> check;
        };

        std::vector<VbResult> results;

        RunOnUIThread([&]()
        {
            auto provider = std::unique_ptr<XamlMetadataProviderOverrider>(new XamlMetadataProviderOverrider(ref new MetadataProvider));
            NullablePropertiesButton::InitDPs();
            auto resetDPs = wil::scope_exit([]() { NullablePropertiesButton::ResetDPs(); });

            const MarkupCase cases[] =
            {
                { L"Boolean", L"NullableBoolean='False'", []() { return NullablePropertiesButton::NullableBooleanProperty; },
                    [](Platform::Object^ v) { return !VbUnbox<bool>(v); } },
                { L"Int32", L"NullableInt32='5'", []() { return NullablePropertiesButton::NullableInt32Property; },
                    [](Platform::Object^ v) { return VbUnbox<int>(v) == 5; } },
                { L"Int64", L"NullableInt64='7'", []() { return NullablePropertiesButton::NullableInt64Property; },
                    [](Platform::Object^ v) { return VbUnbox<int64>(v) == 7; } },
                { L"Single", L"NullableSingle='1.5'", []() { return NullablePropertiesButton::NullableSingleProperty; },
                    [](Platform::Object^ v) { return VbUnbox<float>(v) == 1.5f; } },
                { L"TimeSpan", L"NullableTimeSpan='0:0:2'", []() { return NullablePropertiesButton::NullableTimeSpanProperty; },
                    [](Platform::Object^ v) { return VbUnbox<wfx::TimeSpan>(v).Duration == 20000000LL; } },
                { L"Point", L"NullablePoint='1,2'", []() { return NullablePropertiesButton::NullablePointProperty; },
                    [](Platform::Object^ v) { auto p = VbUnbox<wfx::Point>(v); return p.X == 1.0f && p.Y == 2.0f; } },
                { L"Size", L"NullableSize='3,4'", []() { return NullablePropertiesButton::NullableSizeProperty; },
                    [](Platform::Object^ v) { auto s = VbUnbox<wfx::Size>(v); return s.Width == 3.0f && s.Height == 4.0f; } },
                { L"Rect", L"NullableRect='1,2,3,4'", []() { return NullablePropertiesButton::NullableRectProperty; },
                    [](Platform::Object^ v) { auto r = VbUnbox<wfx::Rect>(v); return r.X == 1.0f && r.Y == 2.0f && r.Width == 3.0f && r.Height == 4.0f; } },
                { L"Color", L"NullableColor='#FF102030'", []() { return NullablePropertiesButton::NullableColorProperty; },
                    [](Platform::Object^ v) { auto c = VbUnbox<::Windows::UI::Color>(v); return c.A == 0xFF && c.R == 0x10 && c.G == 0x20 && c.B == 0x30; } },
                { L"Duration", L"NullableDuration='0:0:5'", []() { return NullablePropertiesButton::NullableDurationProperty; },
                    [](Platform::Object^ v) { auto d = VbUnbox<mux::Duration>(v); return d.Type == mux::DurationType::TimeSpan && d.TimeSpan.Duration == 50000000LL; } },
                { L"CornerRadius", L"NullableCornerRadius='1,2,3,4'", []() { return NullablePropertiesButton::NullableCornerRadiusProperty; },
                    [](Platform::Object^ v) { auto c = VbUnbox<mux::CornerRadius>(v); return c.TopLeft == 1 && c.TopRight == 2 && c.BottomRight == 3 && c.BottomLeft == 4; } },
                { L"Thickness", L"NullableThickness='1,2,3,4'", []() { return NullablePropertiesButton::NullableThicknessProperty; },
                    [](Platform::Object^ v) { auto t = VbUnbox<mux::Thickness>(v); return t.Left == 1 && t.Top == 2 && t.Right == 3 && t.Bottom == 4; } },
                { L"GridLength", L"NullableGridLength='2*'", []() { return NullablePropertiesButton::NullableGridLengthProperty; },
                    [](Platform::Object^ v) { auto g = VbUnbox<mux::GridLength>(v); return g.GridUnitType == mux::GridUnitType::Star && g.Value == 2; } },
                { L"KeyTime", L"NullableKeyTime='0:0:1'", []() { return NullablePropertiesButton::NullableKeyTimeProperty; },
                    [](Platform::Object^ v) { return VbUnbox<xma::KeyTime>(v).TimeSpan.Duration == 10000000LL; } },
                { L"RepeatBehavior", L"NullableRepeatBehavior='3x'", []() { return NullablePropertiesButton::NullableRepeatBehaviorProperty; },
                    [](Platform::Object^ v) { auto r = VbUnbox<xma::RepeatBehavior>(v); return r.Type == xma::RepeatBehaviorType::Count && r.Count == 3; } },
                { L"Visibility", L"NullableVisibility='Collapsed'", []() { return NullablePropertiesButton::NullableVisibilityProperty; },
                    [](Platform::Object^ v) { return VbUnbox<mux::Visibility>(v) == mux::Visibility::Collapsed; } },
                { L"FontWeight", L"NullableFontWeight='Bold'", []() { return NullablePropertiesButton::NullableFontWeightProperty; },
                    [](Platform::Object^ v) { return VbUnbox<::Windows::UI::Text::FontWeight>(v).Weight == 700; } },
                { L"PlainGridLength", L"PlainGridLength='3*'", []() { return NullablePropertiesButton::PlainGridLengthProperty; },
                    [](Platform::Object^ v) { auto g = safe_cast<mux::GridLength>(v); return g.GridUnitType == mux::GridUnitType::Star && g.Value == 3; } },
            };

            DisableErrorReportingScopeGuard errorGuard;
            for (const auto& entry : cases)
            {
                VbResult result;
                result.name = entry.name;
                NullablePropertiesButton^ button = nullptr;
                result.setHr = VbCapture([&]()
                {
                    std::wstring markup = L"<local:NullablePropertiesButton ";
                    markup += c_xmlns;
                    markup += L"xmlns:local='using:Tests.Native.External.Framework' ";
                    markup += entry.attribute;
                    markup += L" />";
                    button = safe_cast<NullablePropertiesButton^>(VbLoad(markup));
                });
                if (SUCCEEDED(result.setHr))
                {
                    result.readHr = VbCapture([&]()
                    {
                        Platform::Object^ value = button->GetValue(entry.property());
                        result.valueMatches = value != nullptr && entry.check(value);
                    });
                }
                results.push_back(result);
            }
        });

        VbLogResults(results);
        VERIFY_ARE_EQUAL(18u, static_cast<unsigned int>(results.size()));
        for (const auto& r : results)
        {
            if (r.name == L"FontWeight")
            {
                // The parser does not convert FontWeight text for an IReference<FontWeight> property.
                VERIFY_IS_TRUE(FAILED(r.setHr));
            }
            else
            {
                VERIFY_ARE_EQUAL(S_OK, r.setHr, r.name.c_str());
                VERIFY_ARE_EQUAL(S_OK, r.readHr, r.name.c_str());
                VERIFY_IS_TRUE(r.valueMatches, r.name.c_str());
            }
        }
    }

    void ValueBoxerCoverageIntegrationTests::VerifyCustomPropertiesUnboxNullAndOtherStoredValues()
    {
        TestCleanupWrapper cleanup;

        struct NullCase
        {
            const wchar_t* name;
            Platform::Type^ type;
            Platform::Object^ value;
        };

        std::vector<VbResult> nullResults;
        std::vector<VbResult> storedResults;
        auto callbackCount = std::make_shared<int>(0);

        RunOnUIThread([&]()
        {
            wfx::TimeSpan oneTick;
            oneTick.Duration = 1;
            ::Windows::UI::Color color;
            color.A = 255; color.R = 1; color.G = 2; color.B = 3;
            mux::Documents::TextRange textRange;
            textRange.StartIndex = 1;
            textRange.Length = 2;

            const NullCase nullCases[] =
            {
                { L"Boolean", bool::typeid, true },
                { L"TimeSpan", wfx::TimeSpan::typeid, oneTick },
                { L"Point", wfx::Point::typeid, wfx::Point(1, 2) },
                { L"Size", wfx::Size::typeid, wfx::Size(1, 2) },
                { L"Rect", wfx::Rect::typeid, wfx::Rect(1, 2, 3, 4) },
                { L"Color", ::Windows::UI::Color::typeid, color },
                { L"CornerRadius", mux::CornerRadius::typeid, mux::CornerRadiusHelper::FromUniformRadius(1) },
                { L"Thickness", mux::Thickness::typeid, mux::ThicknessHelper::FromUniformLength(1) },
                { L"GridLength", mux::GridLength::typeid, mux::GridLengthHelper::FromValueAndType(1, mux::GridUnitType::Star) },
                { L"TextRange", mux::Documents::TextRange::typeid, textRange },
            };

            auto border = ref new xc::Border();
            auto counter = callbackCount;
            auto callback = ref new mux::PropertyChangedCallback(
                [counter](mux::DependencyObject^, mux::DependencyPropertyChangedEventArgs^) { ++(*counter); });

            for (const auto& entry : nullCases)
            {
                VbResult result;
                result.name = entry.name;
                result.setHr = VbCapture([&]()
                {
                    auto dp = mux::DependencyProperty::RegisterAttached(
                        ref new Platform::String((std::wstring(L"VbNull") + entry.name).c_str()),
                        entry.type,
                        xc::Border::typeid,
                        ref new mux::PropertyMetadata(nullptr, callback));
                    const int before = *counter;
                    border->SetValue(dp, entry.value);
                    border->SetValue(dp, nullptr);
                    result.valueMatches = (*counter - before) == 2 && border->GetValue(dp) == nullptr;
                });
                result.readHr = result.setHr;
                nullResults.push_back(result);
            }

            DisableErrorReportingScopeGuard errorGuard;
            auto registerPlain = [](const wchar_t* name, Platform::Type^ type)
            {
                return mux::DependencyProperty::RegisterAttached(ref new Platform::String(name), type, xc::Border::typeid, nullptr);
            };

            {
                VbResult result;
                result.name = L"DurationFromDouble";
                auto dp = registerPlain(L"VbStoredDuration", mux::Duration::typeid);
                result.setHr = VbCapture([&]() { mux::Markup::XamlBindingHelper::SetPropertyFromDouble(border, dp, 2.0); });
                result.readHr = VbCapture([&]()
                {
                    auto d = safe_cast<mux::Duration>(border->GetValue(dp));
                    result.valueMatches = d.Type == mux::DurationType::TimeSpan && d.TimeSpan.Duration == 20000000LL;
                });
                storedResults.push_back(result);
            }
            {
                VbResult result;
                result.name = L"RepeatBehaviorFromDouble";
                auto dp = registerPlain(L"VbStoredRepeatBehavior", xma::RepeatBehavior::typeid);
                result.setHr = VbCapture([&]() { mux::Markup::XamlBindingHelper::SetPropertyFromDouble(border, dp, 2.0); });
                result.readHr = VbCapture([&]()
                {
                    auto r = safe_cast<xma::RepeatBehavior>(border->GetValue(dp));
                    result.valueMatches = r.Type == xma::RepeatBehaviorType::Duration && r.Duration.Duration == 20000000LL;
                });
                storedResults.push_back(result);
            }
            {
                VbResult result;
                result.name = L"KeyTimeFromTimeSpan";
                auto dp = registerPlain(L"VbStoredKeyTime", xma::KeyTime::typeid);
                wfx::TimeSpan threeSeconds;
                threeSeconds.Duration = 30000000LL;
                result.setHr = VbCapture([&]() { mux::Markup::XamlBindingHelper::SetPropertyFromTimeSpan(border, dp, threeSeconds); });
                result.readHr = VbCapture([&]()
                {
                    result.valueMatches = safe_cast<xma::KeyTime>(border->GetValue(dp)).TimeSpan.Duration == 30000000LL;
                });
                storedResults.push_back(result);
            }
            {
                VbResult result;
                result.name = L"FontFamilyFromUri";
                auto dp = registerPlain(L"VbStoredFontFamily", xm::FontFamily::typeid);
                result.setHr = VbCapture([&]()
                {
                    mux::Markup::XamlBindingHelper::SetPropertyFromUri(border, dp, ref new wfx::Uri(L"ms-appx:///Fonts/Unknown.ttf#Unknown"));
                });
                result.readHr = VbCapture([&]()
                {
                    auto family = safe_cast<xm::FontFamily^>(border->GetValue(dp));
                    result.valueMatches = family != nullptr && family->Source != nullptr && wcscmp(family->Source->Data(), L"ms-appx:///Fonts/Unknown.ttf#Unknown") == 0;
                });
                storedResults.push_back(result);
            }
            {
                VbResult result;
                result.name = L"FontWeightFromDouble";
                auto dp = registerPlain(L"VbStoredFontWeight", ::Windows::UI::Text::FontWeight::typeid);
                result.setHr = VbCapture([&]() { mux::Markup::XamlBindingHelper::SetPropertyFromDouble(border, dp, 700.0); });
                result.readHr = VbCapture([&]() { border->GetValue(dp); });
                storedResults.push_back(result);
            }
            {
                VbResult result;
                result.name = L"DateTimeFromInt32";
                auto dp = registerPlain(L"VbStoredDateTime", wfx::DateTime::typeid);
                result.setHr = VbCapture([&]() { mux::Markup::XamlBindingHelper::SetPropertyFromInt32(border, dp, 5); });
                result.readHr = VbCapture([&]() { border->GetValue(dp); });
                storedResults.push_back(result);
            }
            {
                VbResult result;
                result.name = L"TextRangeDefault";
                auto dp = registerPlain(L"VbStoredTextRange", mux::Documents::TextRange::typeid);
                result.setHr = S_OK;
                result.readHr = VbCapture([&]()
                {
                    auto value = border->GetValue(dp);
                    result.valueMatches = value == nullptr ||
                        (safe_cast<mux::Documents::TextRange>(value).StartIndex == 0 && safe_cast<mux::Documents::TextRange>(value).Length == 0);
                });
                storedResults.push_back(result);
            }
        });

        LOG_OUTPUT(L"Null replacement cases:");
        VbLogResults(nullResults);
        LOG_OUTPUT(L"Stored value cases:");
        VbLogResults(storedResults);

        VERIFY_ARE_EQUAL(10u, static_cast<unsigned int>(nullResults.size()));
        for (const auto& r : nullResults)
        {
            VERIFY_ARE_EQUAL(S_OK, r.setHr, r.name.c_str());
            VERIFY_IS_TRUE(r.valueMatches, r.name.c_str());
        }

        VERIFY_ARE_EQUAL(7u, static_cast<unsigned int>(storedResults.size()));
        for (const auto& r : storedResults)
        {
            VERIFY_ARE_EQUAL(S_OK, r.setHr, r.name.c_str());
        }
        for (const wchar_t* name : { L"DurationFromDouble", L"RepeatBehaviorFromDouble", L"KeyTimeFromTimeSpan", L"FontFamilyFromUri", L"TextRangeDefault" })
        {
            const VbResult* r = VbFind(storedResults, name);
            VERIFY_IS_NOT_NULL(r);
            VERIFY_ARE_EQUAL(S_OK, r->readHr, name);
            VERIFY_IS_TRUE(r->valueMatches, name);
        }
        // A number stored on a FontWeight property is not a FontWeight value; an Int32 is not a DateTime.
        VERIFY_ARE_EQUAL(E_UNEXPECTED, VbFind(storedResults, L"FontWeightFromDouble")->readHr);
        VERIFY_ARE_EQUAL(E_NOTIMPL, VbFind(storedResults, L"DateTimeFromInt32")->readHr);
    }

    void ValueBoxerCoverageIntegrationTests::VerifyObjectKeyFrameValuesOnNullableCustomProperties()
    {
        TestCleanupWrapper cleanup;

        struct KeyFrameCase
        {
            const wchar_t* name;
            const wchar_t* targetProperty;
            const wchar_t* keyFrameValue;
            std::function<mux::DependencyProperty^()> property;
        };

        const KeyFrameCase cases[] =
        {
            { L"Boolean", L"NullableBoolean", L"<x:Boolean>True</x:Boolean>", []() { return NullablePropertiesButton::NullableBooleanProperty; } },
            { L"Single", L"NullableSingle", L"<x:Double>2.5</x:Double>", []() { return NullablePropertiesButton::NullableSingleProperty; } },
            { L"Int64", L"NullableInt64", L"<x:Int32>3</x:Int32>", []() { return NullablePropertiesButton::NullableInt64Property; } },
            { L"GridLength", L"NullableGridLength", L"<GridLength>2*</GridLength>", []() { return NullablePropertiesButton::NullableGridLengthProperty; } },
            { L"FontWeight", L"NullableFontWeight", L"<FontWeight>Bold</FontWeight>", []() { return NullablePropertiesButton::NullableFontWeightProperty; } },
            { L"ThemeColor", L"NullableColor", L"<ThemeResource ResourceKey='SystemAccentColor' />", []() { return NullablePropertiesButton::NullableColorProperty; } },
        };

        std::vector<VbResult> results;
        std::vector<NullablePropertiesButton^> buttons(_countof(cases));
        std::shared_ptr<XamlMetadataProviderOverrider> provider;
        auto providerGuard = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    NullablePropertiesButton::ResetDPs();
                    provider.reset();
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            provider = std::make_shared<XamlMetadataProviderOverrider>(ref new MetadataProvider);
            NullablePropertiesButton::InitDPs();

            DisableErrorReportingScopeGuard errorGuard;
            auto panel = ref new xc::StackPanel();
            for (size_t i = 0; i < _countof(cases); ++i)
            {
                VbResult result;
                result.name = cases[i].name;
                result.setHr = VbCapture([&]()
                {
                    std::wstring markup = L"<Grid ";
                    markup += c_xmlns;
                    markup += L"xmlns:local='using:Tests.Native.External.Framework'><Grid.Resources><Storyboard x:Key='sb'>"
                        L"<ObjectAnimationUsingKeyFrames Storyboard.TargetName='target' Storyboard.TargetProperty='";
                    markup += cases[i].targetProperty;
                    markup += L"'><DiscreteObjectKeyFrame KeyTime='0'><DiscreteObjectKeyFrame.Value>";
                    markup += cases[i].keyFrameValue;
                    markup += L"</DiscreteObjectKeyFrame.Value></DiscreteObjectKeyFrame></ObjectAnimationUsingKeyFrames>"
                        L"</Storyboard></Grid.Resources><local:NullablePropertiesButton x:Name='target' /></Grid>";
                    auto grid = safe_cast<xc::Grid^>(VbLoad(markup));
                    buttons[i] = safe_cast<NullablePropertiesButton^>(grid->Children->GetAt(0));
                    panel->Children->Append(grid);
                    safe_cast<xma::Storyboard^>(grid->Resources->Lookup(L"sb"))->Begin();
                });
                results.push_back(result);
            }
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            for (size_t i = 0; i < _countof(cases); ++i)
            {
                if (SUCCEEDED(results[i].setHr))
                {
                    results[i].readHr = VbCapture([&]()
                    {
                        results[i].valueMatches = buttons[i]->GetValue(cases[i].property()) != nullptr;
                    });
                }
            }
            buttons.clear();
        });

        VbLogResults(results);
        VERIFY_ARE_EQUAL(6u, static_cast<unsigned int>(results.size()));
        for (const auto& r : results)
        {
            VERIFY_ARE_EQUAL(S_OK, r.setHr, r.name.c_str());
            VERIFY_ARE_EQUAL(S_OK, r.readHr, r.name.c_str());
            VERIFY_IS_TRUE(r.valueMatches, r.name.c_str());
        }
    }

    void ValueBoxerCoverageIntegrationTests::VerifyConvertValueResultsForCoreCreatedValues()
    {
        TestCleanupWrapper cleanup;

        struct ConvertCase
        {
            const wchar_t* name;
            Platform::Type^ type;
            const wchar_t* text;
            std::function<bool(Platform::Object^)> check;
        };

        std::vector<VbResult> results;
        HRESULT templateHr = E_PENDING;
        bool templateTypeEmpty = false;

        RunOnUIThread([&]()
        {
            const ConvertCase cases[] =
            {
                { L"Boolean", bool::typeid, L"True", [](Platform::Object^ v) { return safe_cast<bool>(v); } },
                { L"FontWeight", ::Windows::UI::Text::FontWeight::typeid, L"Bold",
                    [](Platform::Object^ v) { return safe_cast<::Windows::UI::Text::FontWeight>(v).Weight == 700; } },
                { L"Duration", mux::Duration::typeid, L"0:0:5",
                    [](Platform::Object^ v) { auto d = safe_cast<mux::Duration>(v); return d.Type == mux::DurationType::TimeSpan && d.TimeSpan.Duration == 50000000LL; } },
                { L"CornerRadius", mux::CornerRadius::typeid, L"1,2,3,4",
                    [](Platform::Object^ v) { auto c = safe_cast<mux::CornerRadius>(v); return c.TopLeft == 1 && c.TopRight == 2 && c.BottomRight == 3 && c.BottomLeft == 4; } },
                { L"KeyTime", xma::KeyTime::typeid, L"0:0:1",
                    [](Platform::Object^ v) { return safe_cast<xma::KeyTime>(v).TimeSpan.Duration == 10000000LL; } },
                { L"RepeatBehavior", xma::RepeatBehavior::typeid, L"3x",
                    [](Platform::Object^ v) { auto r = safe_cast<xma::RepeatBehavior>(v); return r.Type == xma::RepeatBehaviorType::Count && r.Count == 3; } },
                // TextRange is not listed: converting text to a TextRange creates the core TextRange from a string value,
                // which CTextRange::Create does not expect (it asserts on checked builds and terminates the test process).
            };

            DisableErrorReportingScopeGuard errorGuard;
            for (const auto& entry : cases)
            {
                VbResult result;
                result.name = entry.name;
                Platform::Object^ converted = nullptr;
                LOG_OUTPUT(L"Converting '%s' to %s", entry.text, entry.name);
                result.setHr = VbCapture([&]() { converted = VbConvert(entry.type, entry.text); });
                if (SUCCEEDED(result.setHr))
                {
                    LOG_OUTPUT(L"Converted %s: 0x%08x", entry.name, result.setHr);
                    result.readHr = VbCapture([&]() { result.valueMatches = converted != nullptr && entry.check(converted); });
                }
                results.push_back(result);
            }

            templateHr = VbCapture([&]()
            {
                auto controlTemplate = ref new xc::ControlTemplate();
                controlTemplate->TargetType = wxi::TypeName();
                templateTypeEmpty = controlTemplate->TargetType.Name == nullptr || controlTemplate->TargetType.Name->Length() == 0;
            });
        });

        VbLogResults(results);
        LOG_OUTPUT(L"ControlTemplate empty TargetType: hr=0x%08x empty=%d", templateHr, templateTypeEmpty ? 1 : 0);

        VERIFY_ARE_EQUAL(6u, static_cast<unsigned int>(results.size()));
        for (const auto& r : results)
        {
            VERIFY_ARE_EQUAL(S_OK, r.setHr, r.name.c_str());
            VERIFY_ARE_EQUAL(S_OK, r.readHr, r.name.c_str());
            VERIFY_IS_TRUE(r.valueMatches, r.name.c_str());
        }
        VERIFY_ARE_EQUAL(S_OK, templateHr);
        VERIFY_IS_TRUE(templateTypeEmpty);
    }

    void ValueBoxerCoverageIntegrationTests::VerifyMarkupTextEdgeCasesAndUnresolvedDefaultStyleKey()
    {
        TestCleanupWrapper cleanup;

        HRESULT escapedHr = E_PENDING;
        std::wstring escapedText = L"<unset>";
        HRESULT splitHr = E_PENDING;
        std::wstring splitText;
        HRESULT deferredTransformHr = E_PENDING;
        HRESULT deferredRunHr = E_PENDING;
        HRESULT styleKeyHr = E_PENDING;

        xc::Grid^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = ref new xc::Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;

            escapedHr = VbCapture([&]()
            {
                auto textBlock = safe_cast<xc::TextBlock^>(VbLoad(std::wstring(L"<TextBlock ") + c_xmlns + L"Text='{}' />"));
                escapedText = textBlock->Text == nullptr ? L"" : textBlock->Text->Data();
            });

            splitHr = VbCapture([&]()
            {
                auto textBlock = safe_cast<xc::TextBlock^>(VbLoad(std::wstring(L"<TextBlock ") + c_xmlns + L">abc<!-- split --> def</TextBlock>"));
                splitText = textBlock->Text == nullptr ? L"" : textBlock->Text->Data();
            });

            // Deferred elements in collections whose owners are not panels.
            deferredTransformHr = VbCapture([&]()
            {
                auto border = safe_cast<xc::Border^>(VbLoad(std::wstring(L"<Border ") + c_xmlns +
                    L"><Border.RenderTransform><TransformGroup><RotateTransform x:Name='deferredRotate' x:Load='False' Angle='5' /></TransformGroup></Border.RenderTransform></Border>"));
                root->Children->Append(border);
                border->FindName(L"deferredRotate");
            });

            deferredRunHr = VbCapture([&]()
            {
                auto textBlock = safe_cast<xc::TextBlock^>(VbLoad(std::wstring(L"<TextBlock ") + c_xmlns +
                    L"><Run Text='a' /><Run x:Name='deferredRun' x:Load='False' Text='b' /></TextBlock>"));
                root->Children->Append(textBlock);
                textBlock->FindName(L"deferredRun");
            });

            styleKeyHr = VbCapture([&]()
            {
                auto control = ref new ValueBoxerCoverageTestTypes::UnresolvedDefaultStyleKeyControl();
                root->Children->Append(control);
            });
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"escaped: hr=0x%08x text='%s'", escapedHr, escapedText.c_str());
        LOG_OUTPUT(L"split: hr=0x%08x text='%s'", splitHr, splitText.c_str());
        LOG_OUTPUT(L"deferred transform: hr=0x%08x, deferred run: hr=0x%08x", deferredTransformHr, deferredRunHr);
        LOG_OUTPUT(L"unresolved DefaultStyleKey: hr=0x%08x", styleKeyHr);

        VERIFY_ARE_EQUAL(S_OK, escapedHr);
        VERIFY_IS_TRUE(escapedText.empty());
        VERIFY_ARE_EQUAL(S_OK, splitHr);
        VERIFY_ARE_EQUAL(std::wstring(L"abc def"), splitText);
        VERIFY_ARE_EQUAL(S_OK, deferredTransformHr);
        VERIFY_ARE_EQUAL(S_OK, deferredRunHr);
        // The type name has an assembly part but no version part, which TypeNameHelper rejects with E_UNEXPECTED.
        VERIFY_ARE_EQUAL(E_UNEXPECTED, styleKeyHr);
    }

    void ValueBoxerCoverageIntegrationTests::VerifySingularAndEdgeOnTransformsInHitTesting()
    {
        TestCleanupWrapper cleanup;

        HRESULT inverseHr = E_PENDING;
        bool inverseIsNull = false;

        struct HitCase
        {
            const wchar_t* name;
            std::function<void(xc::Grid^)> configure;
            bool useRect;
        };

        std::vector<VbResult> results;
        xc::Grid^ root = nullptr;
        std::vector<xc::Grid^> parents;
        std::vector<xc::Border^> children;

        const HitCase cases[] =
        {
            { L"ScaleZ0-Rect", [](xc::Grid^ g) { auto t = ref new xm3d::CompositeTransform3D(); t->ScaleZ = 0; g->Transform3D = t; }, true },
            { L"RotationY90-Point", [](xc::Grid^ g) { auto t = ref new xm3d::CompositeTransform3D(); t->RotationY = 90; g->Transform3D = t; }, false },
            { L"RotationY90-Rect", [](xc::Grid^ g) { auto t = ref new xm3d::CompositeTransform3D(); t->RotationY = 90; g->Transform3D = t; }, true },
            { L"DegenerateProjection-Point", [](xc::Grid^ g)
                {
                    xm3d::Matrix3D m = {};
                    m.M22 = 1; m.M33 = 1; m.M44 = 1;
                    auto projection = ref new xm::Matrix3DProjection();
                    projection->ProjectionMatrix = m;
                    g->Projection = projection;
                }, false },
        };

        RunOnUIThread([&]()
        {
            inverseHr = VbCapture([&]()
            {
                auto transform = ref new xm::MatrixTransform();
                xm::Matrix matrix = {};
                matrix.M11 = 1e-20;
                matrix.M12 = 1e-20;
                matrix.M22 = 1e-20;
                transform->Matrix = matrix;
                inverseIsNull = transform->Inverse == nullptr;
            });

            root = ref new xc::Grid();
            root->Width = 400;
            root->Height = 400;
            for (const auto& entry : cases)
            {
                auto parent = ref new xc::Grid();
                parent->Width = 100;
                parent->Height = 100;
                parent->HorizontalAlignment = mux::HorizontalAlignment::Left;
                parent->VerticalAlignment = mux::VerticalAlignment::Top;
                auto child = ref new xc::Border();
                child->Width = 50;
                child->Height = 50;
                child->Background = ref new xm::SolidColorBrush(Microsoft::UI::Colors::Red);
                parent->Children->Append(child);
                entry.configure(parent);
                root->Children->Append(parent);
                parents.push_back(parent);
                children.push_back(child);
            }
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            for (size_t i = 0; i < _countof(cases); ++i)
            {
                VbResult result;
                result.name = cases[i].name;
                result.setHr = S_OK;
                result.readHr = VbCapture([&]()
                {
                    unsigned int count = 0;
                    auto elements = cases[i].useRect
                        ? xm::VisualTreeHelper::FindElementsInHostCoordinates(wfx::Rect(0, 0, 400, 400), children[i])
                        : xm::VisualTreeHelper::FindElementsInHostCoordinates(wfx::Point(10, 10), children[i]);
                    for (auto element : elements)
                    {
                        (void)element;
                        ++count;
                    }
                    LOG_OUTPUT(L"%s: %u element(s)", cases[i].name, count);
                });
                results.push_back(result);
            }
        });

        LOG_OUTPUT(L"MatrixTransform with an underflowing determinant: hr=0x%08x inverseIsNull=%d", inverseHr, inverseIsNull ? 1 : 0);
        VbLogResults(results);

        // 1/determinant is not finite, so the matrix is treated as not invertible.
        VERIFY_ARE_EQUAL(E_FAIL, inverseHr);
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(results.size()));
        for (const auto& r : results)
        {
            VERIFY_ARE_EQUAL(S_OK, r.readHr, r.name.c_str());
        }
    }

} } } } } }
