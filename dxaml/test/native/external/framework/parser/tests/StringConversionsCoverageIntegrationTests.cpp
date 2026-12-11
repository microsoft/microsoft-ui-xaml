// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <SafeEventRegistration.h>
#include <TestEvent.h>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include "StringConversionsCoverageIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Animation;
using namespace Microsoft::UI::Xaml::Media::Media3D;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using Microsoft::UI::Xaml::Input::ManipulationModes;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Parser {

    namespace
    {
        // XamlReader.Load reports every markup conversion failure as E_XAMLPARSEFAILED.
        const HRESULT c_xamlParseFailed = static_cast<HRESULT>(0x802B000A);

        // Storyboard.Begin originates E_NER_INVALID_OPERATION when the target property path cannot be resolved
        // (CTimeline::ResolveLocalTarget), and the public API returns it unchanged.
        const HRESULT c_invalidOperation = static_cast<HRESULT>(0x800F1000);

        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

        // The test infrastructure converts text XAML to XBFv2 by default (EnforceXbfV2Stream); the product
        // default writes text directly through the ObjectWriter. Run each scenario on both routes.
        template <typename TBody>
        void ForEachParserRoute(TBody body)
        {
            for (bool enforceXbfV2Stream : { true, false })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");
                body();
            }
        }

        template <typename TFunc>
        HRESULT CaptureHResult(TFunc&& func)
        {
            try
            {
                func();
                return S_OK;
            }
            catch (Exception^ e)
            {
                return e->HResult;
            }
        }

        std::wstring Element(const wchar_t* tag, const std::wstring& attributes)
        {
            return std::wstring(L"<") + tag + c_xmlns + L" " + attributes + L"/>";
        }

        // Loads each markup on the UI thread and verifies on the test thread that every load fails with
        // E_XAMLPARSEFAILED.
        void VerifyLoadsFail(const std::vector<std::wstring>& markups)
        {
            std::vector<HRESULT> results(markups.size(), S_OK);
            {
                DisableErrorReportingScopeGuard disableErrors;
                RunOnUIThread([&]()
                {
                    for (size_t i = 0; i < markups.size(); ++i)
                    {
                        results[i] = CaptureHResult([&]() { XamlReader::Load(ref new String(markups[i].c_str())); });
                    }
                });
            }

            for (size_t i = 0; i < markups.size(); ++i)
            {
                LOG_OUTPUT(L"Load of %s returned 0x%08X", markups[i].c_str(), results[i]);
                VERIFY_ARE_EQUAL(c_xamlParseFailed, results[i]);
            }
        }

        bool IsCloseRelative(double expected, double actual)
        {
            return std::abs(expected - actual) <= std::abs(expected) * 1e-6;
        }
    }

    bool StringConversionsCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool StringConversionsCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool StringConversionsCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void StringConversionsCoverageIntegrationTests::VerifyNumericAttributeEdgeCases()
    {
        TestCleanupWrapper cleanup;

        const std::wstring markup = std::wstring(L"<Canvas") + c_xmlns + L">"
            L"<Border x:Name='exponents' Canvas.Left='25e-1' Canvas.Top='2.5e+001' MaxWidth='Infinity' MaxHeight='Infinity  '/>"
            L"<Border x:Name='largeExponent' Canvas.Left='4e030' Grid.Row='7'/>"
            L"</Canvas>";

        ForEachParserRoute([&]()
        {
            struct
            {
                HRESULT load = E_FAIL;
                double left = 0;
                double top = 0;
                bool maxWidthIsLocal = false;
                double maxWidth = 0;
                bool maxHeightIsLocal = false;
                double maxHeight = 0;
                double largeLeft = 0;
                int row = 0;
            } r;

            RunOnUIThread([&]()
            {
                r.load = CaptureHResult([&]()
                {
                    auto canvas = safe_cast<Canvas^>(XamlReader::Load(ref new String(markup.c_str())));
                    auto exponents = safe_cast<Border^>(canvas->FindName(L"exponents"));
                    auto largeExponent = safe_cast<Border^>(canvas->FindName(L"largeExponent"));

                    r.left = Canvas::GetLeft(exponents);
                    r.top = Canvas::GetTop(exponents);

                    // MaxWidth/MaxHeight default to Infinity, so check that the markup value is the local value.
                    auto maxWidth = exponents->ReadLocalValue(FrameworkElement::MaxWidthProperty);
                    r.maxWidthIsLocal = maxWidth != DependencyProperty::UnsetValue;
                    r.maxWidth = r.maxWidthIsLocal ? safe_cast<double>(maxWidth) : 0;
                    auto maxHeight = exponents->ReadLocalValue(FrameworkElement::MaxHeightProperty);
                    r.maxHeightIsLocal = maxHeight != DependencyProperty::UnsetValue;
                    r.maxHeight = r.maxHeightIsLocal ? safe_cast<double>(maxHeight) : 0;

                    r.largeLeft = Canvas::GetLeft(largeExponent);
                    r.row = Grid::GetRow(largeExponent);
                });
            });

            LOG_OUTPUT(L"load=0x%08X left=%f top=%f maxWidth=%f (local=%d) maxHeight=%f (local=%d) largeLeft=%e row=%d",
                r.load, r.left, r.top, r.maxWidth, r.maxWidthIsLocal, r.maxHeight, r.maxHeightIsLocal, r.largeLeft, r.row);
            VERIFY_ARE_EQUAL(S_OK, r.load);

            // A signed exponent scales the mantissa: 25e-1 is 2.5 and 2.5e+001 is 25.
            VERIFY_ARE_EQUAL(2.5, r.left);
            VERIFY_ARE_EQUAL(25.0, r.top);

            // "Infinity" is a special Double value; trailing white space after it is allowed.
            VERIFY_IS_TRUE(r.maxWidthIsLocal);
            VERIFY_IS_TRUE(std::isinf(r.maxWidth) && r.maxWidth > 0);
            VERIFY_IS_TRUE(r.maxHeightIsLocal);
            VERIFY_IS_TRUE(std::isinf(r.maxHeight) && r.maxHeight > 0);

            // A three digit exponent (with a leading zero) is still a plain number: 4e030 is 4 * 10^30.
            VERIFY_IS_TRUE(IsCloseRelative(4e30, r.largeLeft));
            VERIFY_ARE_EQUAL(7, r.row);

            VerifyLoadsFail({
                // Text that is neither a number nor Infinity/NaN, and Infinity followed by other text.
                Element(L"Border", L"Opacity='abc'"),
                Element(L"Border", L"Opacity='Infinityx'"),
                // An exponent outside the Double range.
                Element(L"Canvas", L"Canvas.Top='1e999'"),
                // Int32 values must have digits and fit into 32 signed bits.
                Element(L"Border", L"Grid.Row=''"),
                Element(L"Border", L"Grid.Row='-'"),
                Element(L"Border", L"Grid.Row='2147483648'"),
                Element(L"Border", L"Grid.Row='4294967296'"),
                Element(L"Border", L"Grid.Row='99999999999'"),
            });
        });
    }

    void StringConversionsCoverageIntegrationTests::VerifyTimeSpanAndRepeatBehaviorAttributeEdgeCases()
    {
        TestCleanupWrapper cleanup;

        const std::wstring markup = Element(L"Storyboard", L"BeginTime='-1.02:03:04.5' RepeatBehavior='2.5x'");

        ForEachParserRoute([&]()
        {
            struct
            {
                HRESULT load = E_FAIL;
                bool hasBeginTime = false;
                long long beginTicks = 0;
                RepeatBehaviorType repeatType = RepeatBehaviorType::Forever;
                double repeatCount = 0;
            } r;

            RunOnUIThread([&]()
            {
                r.load = CaptureHResult([&]()
                {
                    auto storyboard = safe_cast<Storyboard^>(XamlReader::Load(ref new String(markup.c_str())));
                    auto beginTime = storyboard->BeginTime;
                    r.hasBeginTime = beginTime != nullptr;
                    r.beginTicks = beginTime ? beginTime->Value.Duration : 0;
                    r.repeatType = storyboard->RepeatBehavior.Type;
                    r.repeatCount = storyboard->RepeatBehavior.Count;
                });
            });

            LOG_OUTPUT(L"load=0x%08X beginTime=%lld (set=%d) repeatType=%d repeatCount=%f",
                r.load, r.beginTicks, r.hasBeginTime, static_cast<int>(r.repeatType), r.repeatCount);
            VERIFY_ARE_EQUAL(S_OK, r.load);

            // -(1 day + 2 h + 3 min + 4.5 s) = -93784.5 s = -937845000000 ticks of 100 ns.
            VERIFY_IS_TRUE(r.hasBeginTime);
            VERIFY_ARE_EQUAL(-937845000000LL, r.beginTicks);
            VERIFY_IS_TRUE(r.repeatType == RepeatBehaviorType::Count);
            VERIFY_ARE_EQUAL(2.5, r.repeatCount);

            VerifyLoadsFail({
                // Days and hours need minutes.
                Element(L"Storyboard", L"BeginTime='1.02'"),
                // More than nine fractional second digits overflow.
                Element(L"Storyboard", L"BeginTime='0:0:0.0000000001'"),
                // Minutes and hours must be below 60 and 24.
                Element(L"Storyboard", L"BeginTime='0:60:00'"),
                Element(L"Storyboard", L"BeginTime='25:00:00'"),
                // Too many days, and a seconds segment with more than seven digits.
                Element(L"Storyboard", L"BeginTime='99999'"),
                Element(L"Storyboard", L"BeginTime='0:0:00000001'"),
                // Repeat counts can't be negative.
                Element(L"Storyboard", L"RepeatBehavior='-2x'"),
            });
        });
    }

    void StringConversionsCoverageIntegrationTests::VerifyMatrixAndMatrix3DAttributeFormats()
    {
        TestCleanupWrapper cleanup;

        ForEachParserRoute([&]()
        {
            struct
            {
                HRESULT load = E_FAIL;
                Matrix matrix{};
                bool identityIsLocal = false;
                Matrix3D identity{};
                Matrix3D spaced{};
                Matrix3D commaSpaced{};
            } r;

            RunOnUIThread([&]()
            {
                r.load = CaptureHResult([&]()
                {
                    auto transform = safe_cast<MatrixTransform^>(XamlReader::Load(ref new String(
                        Element(L"MatrixTransform", L"Matrix='2, 0.5, -1, 3, 5, 6'").c_str())));
                    r.matrix = transform->Matrix;

                    auto identity = safe_cast<Matrix3DProjection^>(XamlReader::Load(ref new String(
                        Element(L"Matrix3DProjection", L"ProjectionMatrix=' Identity'").c_str())));
                    r.identityIsLocal = identity->ReadLocalValue(Matrix3DProjection::ProjectionMatrixProperty) != DependencyProperty::UnsetValue;
                    r.identity = identity->ProjectionMatrix;

                    auto spaced = safe_cast<Matrix3DProjection^>(XamlReader::Load(ref new String(
                        Element(L"Matrix3DProjection", L"ProjectionMatrix='2 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1'").c_str())));
                    r.spaced = spaced->ProjectionMatrix;

                    auto commaSpaced = safe_cast<Matrix3DProjection^>(XamlReader::Load(ref new String(
                        Element(L"Matrix3DProjection", L"ProjectionMatrix='1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 3, 4, 5, 1'").c_str())));
                    r.commaSpaced = commaSpaced->ProjectionMatrix;
                });
            });

            VERIFY_ARE_EQUAL(S_OK, r.load);

            LOG_OUTPUT(L"Matrix {%f, %f, %f, %f, %f, %f}", r.matrix.M11, r.matrix.M12, r.matrix.M21, r.matrix.M22, r.matrix.OffsetX, r.matrix.OffsetY);
            VERIFY_ARE_EQUAL(2.0, r.matrix.M11);
            VERIFY_ARE_EQUAL(0.5, r.matrix.M12);
            VERIFY_ARE_EQUAL(-1.0, r.matrix.M21);
            VERIFY_ARE_EQUAL(3.0, r.matrix.M22);
            VERIFY_ARE_EQUAL(5.0, r.matrix.OffsetX);
            VERIFY_ARE_EQUAL(6.0, r.matrix.OffsetY);

            auto verifyMatrix3D = [](const Matrix3D& m, const double (&expected)[16])
            {
                const double actual[16] = {
                    m.M11, m.M12, m.M13, m.M14,
                    m.M21, m.M22, m.M23, m.M24,
                    m.M31, m.M32, m.M33, m.M34,
                    m.OffsetX, m.OffsetY, m.OffsetZ, m.M44 };
                for (int i = 0; i < 16; ++i)
                {
                    LOG_OUTPUT(L"Matrix3D[%d] expected %f actual %f", i, expected[i], actual[i]);
                    VERIFY_ARE_EQUAL(expected[i], actual[i]);
                }
            };

            // " Identity" (leading white space) is the identity matrix, set locally.
            VERIFY_IS_TRUE(r.identityIsLocal);
            verifyMatrix3D(r.identity, { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 });
            // Space separated values, and values separated by a comma followed by a space.
            verifyMatrix3D(r.spaced, { 2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 });
            verifyMatrix3D(r.commaSpaced, { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 3, 4, 5, 1 });

            VerifyLoadsFail({
                Element(L"MatrixTransform", L"Matrix='1,0,x,1,0,0'"),
                Element(L"MatrixTransform", L"Matrix='1,0,0'"),
                Element(L"Matrix3DProjection", L"ProjectionMatrix='1,0,x'"),
                Element(L"Matrix3DProjection", L"ProjectionMatrix='1,0,0'"),
            });
        });
    }

    void StringConversionsCoverageIntegrationTests::VerifyConvertValueFlagsEnumColorAndPointEdgeCases()
    {
        TestCleanupWrapper cleanup;

        struct
        {
            HRESULT flags = E_FAIL;
            ManipulationModes flagsValue = ManipulationModes::None;
            HRESULT spacedFlags = E_FAIL;
            ManipulationModes spacedFlagsValue = ManipulationModes::None;
            HRESULT shortColor = E_FAIL;
            ::Windows::UI::Color shortColorValue{};
            HRESULT decimalEnum = E_FAIL;
            Visibility decimalEnumValue = Visibility::Visible;
            std::vector<std::pair<std::wstring, HRESULT>> failures;
        } r;

        {
            DisableErrorReportingScopeGuard disableErrors;
            RunOnUIThread([&]()
            {
                auto element = ref new Border();

                // Flags enum members may be preceded by spaces and separated by one comma with spaces around it.
                r.flags = CaptureHResult([&]()
                {
                    element->SetValue(UIElement::ManipulationModeProperty, XamlBindingHelper::ConvertValue(ManipulationModes::typeid, L"  TranslateX, TranslateY"));
                    r.flagsValue = element->ManipulationMode;
                });
                r.spacedFlags = CaptureHResult([&]()
                {
                    element->SetValue(UIElement::ManipulationModeProperty, XamlBindingHelper::ConvertValue(ManipulationModes::typeid, L"Rotate ,  Scale"));
                    r.spacedFlagsValue = element->ManipulationMode;
                });
                r.shortColor = CaptureHResult([&]()
                {
                    r.shortColorValue = safe_cast<::Windows::UI::Color>(XamlBindingHelper::ConvertValue(::Windows::UI::Color::typeid, L"#0F8"));
                });
                r.decimalEnum = CaptureHResult([&]()
                {
                    element->SetValue(UIElement::VisibilityProperty, XamlBindingHelper::ConvertValue(Visibility::typeid, L"1"));
                    r.decimalEnumValue = element->Visibility;
                });

                auto addFailure = [&](const wchar_t* label, Type^ type, String^ text)
                {
                    r.failures.emplace_back(label, CaptureHResult([&]() { XamlBindingHelper::ConvertValue(type, text); }));
                };
                addFailure(L"ManipulationModes ',TranslateX'", ManipulationModes::typeid, L",TranslateX");
                addFailure(L"ManipulationModes 'TranslateX,,TranslateY'", ManipulationModes::typeid, L"TranslateX,,TranslateY");
                addFailure(L"Color '#'", ::Windows::UI::Color::typeid, L"#");
                addFailure(L"Point '1,2,3'", ::Windows::Foundation::Point::typeid, L"1,2,3");
                addFailure(L"Visibility '2147483648'", Visibility::typeid, L"2147483648");
                addFailure(L"Visibility '4294967296'", Visibility::typeid, L"4294967296");
                addFailure(L"Visibility '99999999999'", Visibility::typeid, L"99999999999");
                // Point text that ends with an embedded NUL character is rejected (the NUL is not white space), also when
                // its first value has more than nine digits or an exponent outside the Double range.
                addFailure(L"Point '1234567890123,1<NUL>'", ::Windows::Foundation::Point::typeid, ref new String(L"1234567890123,1\0", 16));
                addFailure(L"Point '1e999,1<NUL>'", ::Windows::Foundation::Point::typeid, ref new String(L"1e999,1\0", 8));
            });
        }

        LOG_OUTPUT(L"flags=0x%08X (%u) spacedFlags=0x%08X (%u) shortColor=0x%08X (%u,%u,%u,%u) decimalEnum=0x%08X (%d)",
            r.flags, static_cast<unsigned int>(r.flagsValue), r.spacedFlags, static_cast<unsigned int>(r.spacedFlagsValue),
            r.shortColor, r.shortColorValue.A, r.shortColorValue.R, r.shortColorValue.G, r.shortColorValue.B,
            r.decimalEnum, static_cast<int>(r.decimalEnumValue));

        VERIFY_ARE_EQUAL(S_OK, r.flags);
        VERIFY_IS_TRUE(r.flagsValue == (ManipulationModes::TranslateX | ManipulationModes::TranslateY));
        VERIFY_ARE_EQUAL(S_OK, r.spacedFlags);
        VERIFY_IS_TRUE(r.spacedFlagsValue == (ManipulationModes::Rotate | ManipulationModes::Scale));

        // "#rgb" scales each hex digit by 0x11 and is fully opaque.
        VERIFY_ARE_EQUAL(S_OK, r.shortColor);
        VERIFY_ARE_EQUAL(255, r.shortColorValue.A);
        VERIFY_ARE_EQUAL(0x00, r.shortColorValue.R);
        VERIFY_ARE_EQUAL(0xFF, r.shortColorValue.G);
        VERIFY_ARE_EQUAL(0x88, r.shortColorValue.B);

        // A decimal enum value that names a member converts to that member.
        VERIFY_ARE_EQUAL(S_OK, r.decimalEnum);
        VERIFY_IS_TRUE(r.decimalEnumValue == Visibility::Collapsed);

        // ConvertValue reports every converter failure as E_INVALIDARG.
        VERIFY_ARE_EQUAL(9u, static_cast<unsigned int>(r.failures.size()));
        for (const auto& failure : r.failures)
        {
            LOG_OUTPUT(L"%s returned 0x%08X", failure.first.c_str(), failure.second);
            VERIFY_ARE_EQUAL(E_INVALIDARG, failure.second);
        }
    }

    void StringConversionsCoverageIntegrationTests::VerifyStoryboardTargetPropertyWithEmptyNameSegmentFailsToBegin()
    {
        TestCleanupWrapper cleanup;

        Grid^ root = nullptr;
        Shapes::Rectangle^ rectangle = nullptr;
        Storyboard^ validStoryboard = nullptr;
        auto completedEvent = std::make_shared<Event>();
        auto completedRegistration = CreateSafeEventRegistration(Storyboard, Completed);

        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (completedRegistration.IsAttached())
                    {
                        completedRegistration.Detach();
                    }
                    if (validStoryboard)
                    {
                        validStoryboard->Stop();
                    }
                    validStoryboard = nullptr;
                    rectangle = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the storyboard scene on the UI thread failed.");
            }
        });

        auto createStoryboard = [](Shapes::Rectangle^ target, const wchar_t* targetProperty)
        {
            auto animation = ref new DoubleAnimation();
            animation->To = ref new Box<double>(0.25);
            animation->Duration = DurationHelper::FromTimeSpan(::Windows::Foundation::TimeSpan{ 0 });
            Storyboard::SetTarget(animation, target);
            Storyboard::SetTargetProperty(animation, ref new String(targetProperty));
            auto storyboard = ref new Storyboard();
            storyboard->Children->Append(animation);
            return storyboard;
        };

        RunOnUIThread([&]()
        {
            root = ref new Grid();
            rectangle = ref new Shapes::Rectangle();
            rectangle->Width = 50;
            rectangle->Height = 50;
            root->Children->Append(rectangle);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct
        {
            const wchar_t* path;
            HRESULT begin;
            ClockState state;
        } malformed[] =
        {
            // An empty type name before the period.
            { L"(.Opacity)", S_OK, ClockState::Active },
            // An empty property name after a namespace prefix.
            { L"(a:)", S_OK, ClockState::Active },
        };

        {
            DisableErrorReportingScopeGuard disableErrors;
            RunOnUIThread([&]()
            {
                for (auto& entry : malformed)
                {
                    auto storyboard = createStoryboard(rectangle, entry.path);
                    entry.begin = CaptureHResult([&]() { storyboard->Begin(); });
                    entry.state = storyboard->GetCurrentState();
                }
            });
        }
        TestServices::WindowHelper->WaitForIdle();

        double opacityAfterFailures = 0;
        HRESULT validBegin = E_FAIL;
        RunOnUIThread([&]()
        {
            opacityAfterFailures = rectangle->Opacity;

            validStoryboard = createStoryboard(rectangle, L"(UIElement.Opacity)");
            completedRegistration.Attach(validStoryboard, ref new ::Windows::Foundation::EventHandler<Object^>(
                [completedEvent](Object^, Object^)
                {
                    completedEvent->Set();
                }));
            validBegin = CaptureHResult([&]() { validStoryboard->Begin(); });
        });
        LOG_OUTPUT(L"Begin of '(UIElement.Opacity)' returned 0x%08X", validBegin);
        VERIFY_ARE_EQUAL(S_OK, validBegin);
        completedEvent->WaitForDefault();

        double opacityAfterValid = 0;
        RunOnUIThread([&]()
        {
            opacityAfterValid = rectangle->Opacity;
        });

        for (const auto& entry : malformed)
        {
            LOG_OUTPUT(L"TargetProperty '%s': Begin returned 0x%08X, state %d", entry.path, entry.begin, static_cast<int>(entry.state));
            VERIFY_ARE_EQUAL(c_invalidOperation, entry.begin);
            VERIFY_IS_TRUE(entry.state == ClockState::Stopped);
        }

        LOG_OUTPUT(L"Opacity after the failed storyboards %f, after the valid storyboard %f", opacityAfterFailures, opacityAfterValid);
        VERIFY_ARE_EQUAL(1.0, opacityAfterFailures);
        VERIFY_ARE_EQUAL(0.25, opacityAfterValid);
    }

} } } } } }
