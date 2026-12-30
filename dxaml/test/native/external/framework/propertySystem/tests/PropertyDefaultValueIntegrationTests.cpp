// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PropertyDefaultValueIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <XamlMetadataProviderOverrider.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace PropertyDefaultValueIntegrationTestsTypes {

    // Minimal IXamlType that only describes a type name and its base type, like an app's generated
    // XamlTypeInfo does for a custom control.
    ref class TabStopTestXamlType sealed : public xaml_markup::IXamlType
    {
    internal:
        TabStopTestXamlType(Platform::String^ fullName, wxaml_interop::TypeKind kind, xaml_markup::IXamlType^ baseType)
            : m_fullName(fullName), m_kind(kind), m_baseType(baseType) {}

    public:
        virtual property xaml_markup::IXamlType^ BaseType { xaml_markup::IXamlType^ get() { return m_baseType; } }
        virtual property xaml_markup::IXamlMember^ ContentProperty { xaml_markup::IXamlMember^ get() { return nullptr; } }
        virtual property Platform::String^ FullName { Platform::String^ get() { return m_fullName; } }
        virtual property bool IsArray { bool get() { return false; } }
        virtual property bool IsCollection { bool get() { return false; } }
        virtual property bool IsConstructible { bool get() { return false; } }
        virtual property bool IsDictionary { bool get() { return false; } }
        virtual property bool IsMarkupExtension { bool get() { return false; } }
        virtual property bool IsBindable { bool get() { return false; } }
        virtual property xaml_markup::IXamlType^ ItemType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property xaml_markup::IXamlType^ KeyType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property xaml_markup::IXamlType^ BoxedType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property wxaml_interop::TypeName UnderlyingType { wxaml_interop::TypeName get() { return { m_fullName, m_kind }; } }

        virtual Platform::Object^ ActivateInstance() { throw ref new Platform::NotImplementedException(); }
        virtual xaml_markup::IXamlMember^ GetMember(Platform::String^) { return nullptr; }
        virtual void AddToVector(Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void AddToMap(Platform::Object^, Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RunInitializer() {}
        virtual Platform::Object^ CreateFromString(Platform::String^) { throw ref new Platform::NotImplementedException(); }

    private:
        Platform::String^ m_fullName;
        wxaml_interop::TypeKind m_kind;
        xaml_markup::IXamlType^ m_baseType;
    };

    // Describes custom (non-WinRT) types named "<prefix><BuiltInBaseShortName>" whose base is the built-in
    // Microsoft.UI.Xaml.Controls type with that short name.
    ref class TabStopTestMetadataProvider sealed : public xaml_markup::IXamlMetadataProvider
    {
    public:
        virtual xaml_markup::IXamlType^ GetXamlType(wxaml_interop::TypeName type)
        {
            return type.Kind == wxaml_interop::TypeKind::Custom ? GetXamlType(type.Name) : nullptr;
        }

        virtual xaml_markup::IXamlType^ GetXamlType(Platform::String^ fullName)
        {
            static constexpr wchar_t c_prefix[] = L"PropertyDefaultValueIntegrationTestsTypes.Custom";
            const size_t prefixLength = ARRAYSIZE(c_prefix) - 1;
            if (fullName == nullptr || fullName->Length() <= prefixLength || wcsncmp(fullName->Data(), c_prefix, prefixLength) != 0)
            {
                return nullptr;
            }

            auto baseName = ref new Platform::String(L"Microsoft.UI.Xaml.Controls.") + ref new Platform::String(fullName->Data() + prefixLength);
            auto baseType = ref new TabStopTestXamlType(baseName, wxaml_interop::TypeKind::Metadata, nullptr);
            return ref new TabStopTestXamlType(fullName, wxaml_interop::TypeKind::Custom, baseType);
        }

        virtual Platform::Array<xaml_markup::XmlnsDefinition>^ GetXmlnsDefinitions() { return ref new Platform::Array<xaml_markup::XmlnsDefinition>(0); }
    };
}

using namespace ::PropertyDefaultValueIntegrationTestsTypes;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    namespace
    {
        Platform::Object^ MetadataDefault(xaml::DependencyProperty^ property, wxaml_interop::TypeName ownerType)
        {
            auto metadata = property->GetMetadata(ownerType);
            VERIFY_IS_NOT_NULL(metadata);
            return metadata->DefaultValue;
        }

        // COM identity through IUnknown; never throws.
        bool IsSameObject(Platform::Object^ a, Platform::Object^ b)
        {
            if (a == nullptr || b == nullptr)
            {
                return a == nullptr && b == nullptr;
            }
            Microsoft::WRL::ComPtr<IUnknown> unknownA;
            Microsoft::WRL::ComPtr<IUnknown> unknownB;
            return SUCCEEDED(reinterpret_cast<IUnknown*>(a)->QueryInterface(IID_PPV_ARGS(&unknownA)))
                && SUCCEEDED(reinterpret_cast<IUnknown*>(b)->QueryInterface(IID_PPV_ARGS(&unknownB)))
                && unknownA.Get() == unknownB.Get();
        }

        // A binding whose source value is a string that cannot be converted to the target property type.
        xaml_data::Binding^ CreateUnconvertibleBinding()
        {
            auto binding = ref new xaml_data::Binding();
            binding->Source = L"this value cannot be converted";
            return binding;
        }

        // Reads the chrome defaults of ListViewItemPresenter and GridViewItemPresenter and checks them against
        // the expected rounded or classic chrome values.
        void VerifyItemPresenterChromeDefaults(bool expectRounded)
        {
            const double expectedDisabledOpacity = expectRounded ? 0.3 : 0.55;
            const double expectedBorder = expectRounded ? 2.0 : 0.0;

            auto selectionIndicator = MetadataDefault(
                xaml_primitives::ListViewItemPresenter::SelectionIndicatorVisualEnabledProperty,
                xaml_primitives::ListViewItemPresenter::typeid);
            VERIFY_ARE_EQUAL(expectRounded, safe_cast<bool>(selectionIndicator));

            auto verifyDisabledOpacity = [expectedDisabledOpacity](xaml::DependencyProperty^ property, wxaml_interop::TypeName presenterType)
            {
                double opacity = safe_cast<double>(MetadataDefault(property, presenterType));
                LOG_OUTPUT(L"DisabledOpacity default %f (expected %f)", opacity, expectedDisabledOpacity);
                VERIFY_IS_TRUE(fabs(opacity - expectedDisabledOpacity) < 0.0001);
            };
            verifyDisabledOpacity(xaml_primitives::ListViewItemPresenter::DisabledOpacityProperty, xaml_primitives::ListViewItemPresenter::typeid);
            verifyDisabledOpacity(xaml_primitives::GridViewItemPresenter::DisabledOpacityProperty, xaml_primitives::GridViewItemPresenter::typeid);
            auto listBorder = safe_cast<xaml::Thickness>(MetadataDefault(
                xaml_primitives::ListViewItemPresenter::SelectedBorderThicknessProperty,
                xaml_primitives::ListViewItemPresenter::typeid));
            auto gridBorder = safe_cast<xaml::Thickness>(MetadataDefault(
                xaml_primitives::GridViewItemPresenter::SelectedBorderThicknessProperty,
                xaml_primitives::GridViewItemPresenter::typeid));
            for (const auto& border : { listBorder, gridBorder })
            {
                VERIFY_ARE_EQUAL(expectedBorder, border.Left);
                VERIFY_ARE_EQUAL(expectedBorder, border.Top);
                VERIFY_ARE_EQUAL(expectedBorder, border.Right);
                VERIFY_ARE_EQUAL(expectedBorder, border.Bottom);
            }
        }
    }

    bool PropertyDefaultValueIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PropertyDefaultValueIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PropertyDefaultValueIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PropertyDefaultValueIntegrationTests::MetadataDefaultsForEnumTypedCoreProperties()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"EdgeUIThemeTransition.Edge defaults to Top.");
            auto edge = safe_cast<xaml_primitives::EdgeTransitionLocation>(MetadataDefault(
                xaml_animation::EdgeUIThemeTransition::EdgeProperty, xaml_animation::EdgeUIThemeTransition::typeid));
            VERIFY_ARE_EQUAL(xaml_primitives::EdgeTransitionLocation::Top, edge);
            VERIFY_ARE_EQUAL(edge, (ref new xaml_animation::EdgeUIThemeTransition())->Edge);

            LOG_OUTPUT(L"TileBrush AlignmentX/AlignmentY default to Center and Stretch to Fill.");
            auto alignmentX = safe_cast<xaml_media::AlignmentX>(MetadataDefault(xaml_media::TileBrush::AlignmentXProperty, xaml_media::ImageBrush::typeid));
            auto alignmentY = safe_cast<xaml_media::AlignmentY>(MetadataDefault(xaml_media::TileBrush::AlignmentYProperty, xaml_media::ImageBrush::typeid));
            auto tileStretch = safe_cast<xaml_media::Stretch>(MetadataDefault(xaml_media::TileBrush::StretchProperty, xaml_media::ImageBrush::typeid));
            VERIFY_ARE_EQUAL(xaml_media::AlignmentX::Center, alignmentX);
            VERIFY_ARE_EQUAL(xaml_media::AlignmentY::Center, alignmentY);
            VERIFY_ARE_EQUAL(xaml_media::Stretch::Fill, tileStretch);
            auto imageBrush = ref new xaml_media::ImageBrush();
            VERIFY_ARE_EQUAL(alignmentX, imageBrush->AlignmentX);
            VERIFY_ARE_EQUAL(alignmentY, imageBrush->AlignmentY);
            VERIFY_ARE_EQUAL(tileStretch, imageBrush->Stretch);

            LOG_OUTPUT(L"TextAlignment defaults to Left for every text control.");
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Left, safe_cast<xaml::TextAlignment>(MetadataDefault(xaml_controls::TextBlock::TextAlignmentProperty, xaml_controls::TextBlock::typeid)));
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Left, safe_cast<xaml::TextAlignment>(MetadataDefault(xaml_controls::TextBox::TextAlignmentProperty, xaml_controls::TextBox::typeid)));
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Left, safe_cast<xaml::TextAlignment>(MetadataDefault(xaml_controls::RichEditBox::TextAlignmentProperty, xaml_controls::RichEditBox::typeid)));
            VERIFY_ARE_EQUAL(xaml::TextAlignment::Left, safe_cast<xaml::TextAlignment>(MetadataDefault(xaml_controls::RichTextBlock::TextAlignmentProperty, xaml_controls::RichTextBlock::typeid)));

            LOG_OUTPUT(L"RichTextBlock.TextWrapping defaults to Wrap, unlike TextBlock.");
            auto richWrapping = safe_cast<xaml::TextWrapping>(MetadataDefault(xaml_controls::RichTextBlock::TextWrappingProperty, xaml_controls::RichTextBlock::typeid));
            VERIFY_ARE_EQUAL(xaml::TextWrapping::Wrap, richWrapping);
            VERIFY_ARE_EQUAL(richWrapping, (ref new xaml_controls::RichTextBlock())->TextWrapping);

            LOG_OUTPUT(L"Image and Viewbox Stretch default to Uniform; Viewbox.StretchDirection to Both.");
            VERIFY_ARE_EQUAL(xaml_media::Stretch::Uniform, safe_cast<xaml_media::Stretch>(MetadataDefault(xaml_controls::Image::StretchProperty, xaml_controls::Image::typeid)));
            VERIFY_ARE_EQUAL(xaml_media::Stretch::Uniform, safe_cast<xaml_media::Stretch>(MetadataDefault(xaml_controls::Viewbox::StretchProperty, xaml_controls::Viewbox::typeid)));
            auto stretchDirection = safe_cast<xaml_controls::StretchDirection>(MetadataDefault(xaml_controls::Viewbox::StretchDirectionProperty, xaml_controls::Viewbox::typeid));
            VERIFY_ARE_EQUAL(xaml_controls::StretchDirection::Both, stretchDirection);
            VERIFY_ARE_EQUAL(stretchDirection, (ref new xaml_controls::Viewbox())->StretchDirection);

            LOG_OUTPUT(L"GradientBrush interpolates in sRGB and maps relative to the bounding box.");
            auto interpolation = safe_cast<xaml_media::ColorInterpolationMode>(MetadataDefault(xaml_media::GradientBrush::ColorInterpolationModeProperty, xaml_media::LinearGradientBrush::typeid));
            auto mapping = safe_cast<xaml_media::BrushMappingMode>(MetadataDefault(xaml_media::GradientBrush::MappingModeProperty, xaml_media::LinearGradientBrush::typeid));
            VERIFY_ARE_EQUAL(xaml_media::ColorInterpolationMode::SRgbLinearInterpolation, interpolation);
            VERIFY_ARE_EQUAL(xaml_media::BrushMappingMode::RelativeToBoundingBox, mapping);
            auto gradient = ref new xaml_media::LinearGradientBrush();
            VERIFY_ARE_EQUAL(interpolation, gradient->ColorInterpolationMode);
            VERIFY_ARE_EQUAL(mapping, gradient->MappingMode);

            LOG_OUTPUT(L"SymbolIcon.Symbol defaults to Emoji.");
            auto symbol = safe_cast<xaml_controls::Symbol>(MetadataDefault(xaml_controls::SymbolIcon::SymbolProperty, xaml_controls::SymbolIcon::typeid));
            VERIFY_ARE_EQUAL(xaml_controls::Symbol::Emoji, symbol);
        });
    }

    void PropertyDefaultValueIntegrationTests::MetadataDefaultsForNumericAndBooleanCoreProperties()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"Easing function parameters.");
            double bounciness = safe_cast<double>(MetadataDefault(xaml_animation::BounceEase::BouncinessProperty, xaml_animation::BounceEase::typeid));
            int bounces = safe_cast<int>(MetadataDefault(xaml_animation::BounceEase::BouncesProperty, xaml_animation::BounceEase::typeid));
            double exponent = safe_cast<double>(MetadataDefault(xaml_animation::ExponentialEase::ExponentProperty, xaml_animation::ExponentialEase::typeid));
            double power = safe_cast<double>(MetadataDefault(xaml_animation::PowerEase::PowerProperty, xaml_animation::PowerEase::typeid));
            int oscillations = safe_cast<int>(MetadataDefault(xaml_animation::ElasticEase::OscillationsProperty, xaml_animation::ElasticEase::typeid));

            VERIFY_ARE_EQUAL(2.0, bounciness);
            VERIFY_ARE_EQUAL(3, bounces);
            VERIFY_ARE_EQUAL(2.0, exponent);
            VERIFY_ARE_EQUAL(2.0, power);
            VERIFY_ARE_EQUAL(3, oscillations);

            auto bounceEase = ref new xaml_animation::BounceEase();
            VERIFY_ARE_EQUAL(bounciness, bounceEase->Bounciness);
            VERIFY_ARE_EQUAL(bounces, bounceEase->Bounces);
            VERIFY_ARE_EQUAL(exponent, (ref new xaml_animation::ExponentialEase())->Exponent);
            VERIFY_ARE_EQUAL(power, (ref new xaml_animation::PowerEase())->Power);
            VERIFY_ARE_EQUAL(oscillations, (ref new xaml_animation::ElasticEase())->Oscillations);

            LOG_OUTPUT(L"EntranceThemeTransition.IsStaggeringEnabled metadata matches a fresh instance.");
            bool staggering = safe_cast<bool>(MetadataDefault(xaml_animation::EntranceThemeTransition::IsStaggeringEnabledProperty, xaml_animation::EntranceThemeTransition::typeid));
            LOG_OUTPUT(L"IsStaggeringEnabled default: %d", staggering);
            VERIFY_ARE_EQUAL(staggering, (ref new xaml_animation::EntranceThemeTransition())->IsStaggeringEnabled);

            LOG_OUTPUT(L"ArcSegment.Size defaults to an empty (0,0) size.");
            auto size = safe_cast<wf::Size>(MetadataDefault(xaml_media::ArcSegment::SizeProperty, xaml_media::ArcSegment::typeid));
            VERIFY_ARE_EQUAL(0.0f, size.Width);
            VERIFY_ARE_EQUAL(0.0f, size.Height);
            auto arcSize = (ref new xaml_media::ArcSegment())->Size;
            VERIFY_ARE_EQUAL(size.Width, arcSize.Width);
            VERIFY_ARE_EQUAL(size.Height, arcSize.Height);
        });
    }

    void PropertyDefaultValueIntegrationTests::MetadataDefaultsDependOnRequestedOwnerType()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            LOG_OUTPUT(L"UIElement.IsTabStop: false for UserControl, true for other controls, false for non-controls.");
            bool userControlTabStop = safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, xaml_controls::UserControl::typeid));
            bool buttonTabStop = safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, xaml_controls::Button::typeid));
            bool borderTabStop = safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, xaml_controls::Border::typeid));
            VERIFY_IS_FALSE(userControlTabStop);
            VERIFY_IS_TRUE(buttonTabStop);
            VERIFY_IS_FALSE(borderTabStop);
            VERIFY_ARE_EQUAL(userControlTabStop, (ref new xaml_controls::UserControl())->IsTabStop);
            VERIFY_ARE_EQUAL(buttonTabStop, (ref new xaml_controls::Button())->IsTabStop);
            VERIFY_ARE_EQUAL(borderTabStop, (ref new xaml_controls::Border())->IsTabStop);

            LOG_OUTPUT(L"Shape.Stretch: Fill for Ellipse and Rectangle, None for Path and Line.");
            auto ellipseStretch = safe_cast<xaml_media::Stretch>(MetadataDefault(xaml_shapes::Shape::StretchProperty, xaml_shapes::Ellipse::typeid));
            auto rectangleStretch = safe_cast<xaml_media::Stretch>(MetadataDefault(xaml_shapes::Shape::StretchProperty, xaml_shapes::Rectangle::typeid));
            auto pathStretch = safe_cast<xaml_media::Stretch>(MetadataDefault(xaml_shapes::Shape::StretchProperty, xaml_shapes::Path::typeid));
            auto lineStretch = safe_cast<xaml_media::Stretch>(MetadataDefault(xaml_shapes::Shape::StretchProperty, xaml_shapes::Line::typeid));
            VERIFY_ARE_EQUAL(xaml_media::Stretch::Fill, ellipseStretch);
            VERIFY_ARE_EQUAL(xaml_media::Stretch::Fill, rectangleStretch);
            VERIFY_ARE_EQUAL(xaml_media::Stretch::None, pathStretch);
            VERIFY_ARE_EQUAL(xaml_media::Stretch::None, lineStretch);
            VERIFY_ARE_EQUAL(ellipseStretch, (ref new xaml_shapes::Ellipse())->Stretch);
            VERIFY_ARE_EQUAL(rectangleStretch, (ref new xaml_shapes::Rectangle())->Stretch);
            VERIFY_ARE_EQUAL(pathStretch, (ref new xaml_shapes::Path())->Stretch);
            VERIFY_ARE_EQUAL(lineStretch, (ref new xaml_shapes::Line())->Stretch);
        });
    }

    void PropertyDefaultValueIntegrationTests::IsTabStopDefaultIsFalseForTypesDerivedFromUserControl()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto provider = std::unique_ptr<XamlMetadataProviderOverrider>(new XamlMetadataProviderOverrider(ref new TabStopTestMetadataProvider()));
            auto customType = [](const wchar_t* builtInBaseShortName) -> wxaml_interop::TypeName
            {
                return { ref new Platform::String(L"PropertyDefaultValueIntegrationTestsTypes.Custom") + ref new Platform::String(builtInBaseShortName), wxaml_interop::TypeKind::Custom };
            };

            const bool userControlTabStop = (ref new xaml_controls::UserControl())->IsTabStop;
            const bool pageTabStop = (ref new xaml_controls::Page())->IsTabStop;
            VERIFY_IS_FALSE(userControlTabStop);
            VERIFY_IS_FALSE(pageTabStop);

            LOG_OUTPUT(L"Page derives from UserControl: its metadata default matches a fresh Page.");
            VERIFY_ARE_EQUAL(pageTabStop, safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, xaml_controls::Page::typeid)));

            LOG_OUTPUT(L"ClearValue on a Page restores the default the Page was created with.");
            auto page = ref new xaml_controls::Page();
            page->IsTabStop = true;
            page->ClearValue(xaml::UIElement::IsTabStopProperty);
            VERIFY_ARE_EQUAL(pageTabStop, page->IsTabStop);

            LOG_OUTPUT(L"Custom types described by the metadata provider follow their built-in base type.");
            VERIFY_ARE_EQUAL(userControlTabStop, safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, customType(L"UserControl"))));
            VERIFY_ARE_EQUAL(pageTabStop, safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, customType(L"Page"))));
            VERIFY_IS_TRUE(safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, customType(L"Control"))));
            VERIFY_IS_TRUE(safe_cast<bool>(MetadataDefault(xaml::UIElement::IsTabStopProperty, customType(L"Button"))));
        });
    }

    void PropertyDefaultValueIntegrationTests::MetadataDefaultsForInheritedTypographyAttachedProperties()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto textBlockType = xaml_controls::TextBlock::typeid;
            bool standardLigatures = safe_cast<bool>(MetadataDefault(xaml_docs::Typography::StandardLigaturesProperty, textBlockType));
            bool contextualAlternates = safe_cast<bool>(MetadataDefault(xaml_docs::Typography::ContextualAlternatesProperty, textBlockType));
            bool historicalLigatures = safe_cast<bool>(MetadataDefault(xaml_docs::Typography::HistoricalLigaturesProperty, textBlockType));
            bool stylisticSet1 = safe_cast<bool>(MetadataDefault(xaml_docs::Typography::StylisticSet1Property, textBlockType));
            int annotationAlternates = safe_cast<int>(MetadataDefault(xaml_docs::Typography::AnnotationAlternatesProperty, textBlockType));

            VERIFY_IS_TRUE(standardLigatures);
            VERIFY_IS_TRUE(contextualAlternates);
            VERIFY_IS_FALSE(historicalLigatures);
            VERIFY_IS_FALSE(stylisticSet1);
            VERIFY_ARE_EQUAL(0, annotationAlternates);

            LOG_OUTPUT(L"A TextBlock with nothing set reports the same values.");
            auto textBlock = ref new xaml_controls::TextBlock();
            VERIFY_ARE_EQUAL(standardLigatures, xaml_docs::Typography::GetStandardLigatures(textBlock));
            VERIFY_ARE_EQUAL(contextualAlternates, xaml_docs::Typography::GetContextualAlternates(textBlock));
            VERIFY_ARE_EQUAL(historicalLigatures, xaml_docs::Typography::GetHistoricalLigatures(textBlock));
            VERIFY_ARE_EQUAL(stylisticSet1, xaml_docs::Typography::GetStylisticSet1(textBlock));
            VERIFY_ARE_EQUAL(annotationAlternates, xaml_docs::Typography::GetAnnotationAlternates(textBlock));
        });
    }

    void PropertyDefaultValueIntegrationTests::MetadataDefaultsForItemChromeFollowRoundedChromeFeature()
    {
        TestCleanupWrapper cleanup;

        {
            LOG_OUTPUT(L"Rounded item chrome forced on.");
            RuntimeEnabledFeatureOverride forceRounded(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceRoundedListViewBaseItemChrome, true);
            RunOnUIThread([]()
            {
                VerifyItemPresenterChromeDefaults(true /* expectRounded */);
            });
        }

        {
            LOG_OUTPUT(L"Rounded item chrome denied.");
            RuntimeEnabledFeatureOverride denyRounded(RuntimeFeatureBehavior::RuntimeEnabledFeature::DenyRoundedListViewBaseItemChrome, true);
            RunOnUIThread([]()
            {
                VerifyItemPresenterChromeDefaults(false /* expectRounded */);
            });
        }

        {
            LOG_OUTPUT(L"Rounded item chrome both forced and denied: deny takes precedence and the classic chrome defaults apply.");
            RuntimeEnabledFeatureOverride forceRounded(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForceRoundedListViewBaseItemChrome, true);
            RuntimeEnabledFeatureOverride denyRounded(RuntimeFeatureBehavior::RuntimeEnabledFeature::DenyRoundedListViewBaseItemChrome, true);
            RunOnUIThread([]()
            {
                VerifyItemPresenterChromeDefaults(false /* expectRounded */);
            });
        }
    }

    void PropertyDefaultValueIntegrationTests::MetadataDefaultsForCalendarViewFonts()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto calendarViewType = xaml_controls::CalendarView::typeid;
            auto calendarView = ref new xaml_controls::CalendarView();

            LOG_OUTPUT(L"The font sizes: a fresh instance, the metadata and a cleared property agree.");
            auto verifyFontSize = [&](xaml::DependencyProperty^ property, double expected)
            {
                VERIFY_ARE_EQUAL(expected, safe_cast<double>(calendarView->GetValue(property)));
                VERIFY_ARE_EQUAL(expected, safe_cast<double>(MetadataDefault(property, calendarViewType)));

                calendarView->SetValue(property, expected + 1);
                calendarView->ClearValue(property);
                VERIFY_ARE_EQUAL(expected, safe_cast<double>(calendarView->GetValue(property)));
            };
            verifyFontSize(xaml_controls::CalendarView::DayItemFontSizeProperty, 20.0);
            verifyFontSize(xaml_controls::CalendarView::MonthYearItemFontSizeProperty, 20.0);
            verifyFontSize(xaml_controls::CalendarView::FirstOfMonthLabelFontSizeProperty, 12.0);
            verifyFontSize(xaml_controls::CalendarView::FirstOfYearDecadeLabelFontSizeProperty, 12.0);

            LOG_OUTPUT(L"So do the three for TodayFontWeight.");
            const auto semiBold = Microsoft::UI::Text::FontWeights::SemiBold.Weight;
            auto todayFontWeight = safe_cast<::Windows::UI::Text::FontWeight>(MetadataDefault(xaml_controls::CalendarView::TodayFontWeightProperty, calendarViewType));
            VERIFY_ARE_EQUAL(semiBold, calendarView->TodayFontWeight.Weight);
            VERIFY_ARE_EQUAL(semiBold, todayFontWeight.Weight);

            calendarView->TodayFontWeight = Microsoft::UI::Text::FontWeights::Light;
            calendarView->ClearValue(xaml_controls::CalendarView::TodayFontWeightProperty);
            VERIFY_ARE_EQUAL(semiBold, calendarView->TodayFontWeight.Weight);
        });
    }

    void PropertyDefaultValueIntegrationTests::MetadataDefaultForTypeNamePropertyIsEmpty()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            // The TypeName default does not name a type: GetMetadata returns a TypeName box with an empty name.
            // Only the name is part of that contract; the Kind of an empty TypeName is not asserted.
            auto value = MetadataDefault(xaml_controls::Frame::SourcePageTypeProperty, xaml_controls::Frame::typeid);
            VERIFY_IS_NOT_NULL(value);
            VERIFY_IS_FALSE(IsSameObject(value, xaml::DependencyProperty::UnsetValue));
            auto typeName = safe_cast<wxaml_interop::TypeName>(value);
            LOG_OUTPUT(L"Default TypeName name: '%s', kind %d", typeName.Name == nullptr ? L"" : typeName.Name->Data(), static_cast<int>(typeName.Kind));
            VERIFY_IS_TRUE(typeName.Name == nullptr || typeName.Name->Length() == 0);

            auto frameTypeName = (ref new xaml_controls::Frame())->SourcePageType;
            VERIFY_IS_TRUE(frameTypeName.Name == nullptr || frameTypeName.Name->Length() == 0);
        });
    }

    void PropertyDefaultValueIntegrationTests::FailedBindingOnDurationTargetDropsLocalValue()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // Timeline.Duration has no per-type default override. A binding whose value cannot be converted and that has no
        // FallbackValue falls back to the default for the property's value type (BindingExpression::GetConvertedFallbackOrDefaultValue
        // -> DependencyObject::GetDefaultValueBase -> StaticStore::GetDefaultValue), a zero-initialized Duration, which is
        // { TimeSpan = 0, Type = Automatic }. A fresh Timeline reports the same value (DurationVO defaults: 0 s, Automatic),
        // so the type-default and fresh-instance contracts coincide for this property.
        xaml_animation::DoubleAnimation^ animation = nullptr;
        const wf::TimeSpan fiveSeconds = { 5LL * 10000000 };

        RunOnUIThread([&]()
        {
            animation = ref new xaml_animation::DoubleAnimation();
            animation->Duration = xaml::DurationHelper::FromTimeSpan(fiveSeconds);
            VERIFY_ARE_EQUAL(xaml::DurationType::TimeSpan, animation->Duration.Type);
            VERIFY_ARE_EQUAL(fiveSeconds.Duration, animation->Duration.TimeSpan.Duration);

            try
            {
                xaml_data::BindingOperations::SetBinding(animation, xaml_animation::Timeline::DurationProperty, CreateUnconvertibleBinding());
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"SetBinding threw HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                VERIFY_FAIL(L"SetBinding with an unconvertible source value must not throw.");
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (animation == nullptr)
            {
                VERIFY_FAIL(L"Setup did not create the binding target.");
                return;
            }

            LOG_OUTPUT(L"Duration falls back to the Automatic duration a fresh animation reports, not the local 5 seconds.");
            auto duration = animation->Duration;
            auto freshDuration = (ref new xaml_animation::DoubleAnimation())->Duration;
            LOG_OUTPUT(L"Duration type %d, timespan %lld (fresh: type %d, timespan %lld)",
                static_cast<int>(duration.Type), duration.TimeSpan.Duration,
                static_cast<int>(freshDuration.Type), freshDuration.TimeSpan.Duration);
            VERIFY_ARE_EQUAL(xaml::DurationType::Automatic, duration.Type);
            VERIFY_ARE_EQUAL(0LL, duration.TimeSpan.Duration);
            VERIFY_ARE_EQUAL(freshDuration.Type, duration.Type);
            VERIFY_ARE_EQUAL(freshDuration.TimeSpan.Duration, duration.TimeSpan.Duration);
            VERIFY_ARE_NOT_EQUAL(fiveSeconds.Duration, duration.TimeSpan.Duration);

            LOG_OUTPUT(L"The binding (not the old local value) is now the local value of Duration.");
            auto durationLocal = animation->ReadLocalValue(xaml_animation::Timeline::DurationProperty);
            VERIFY_IS_FALSE(IsSameObject(durationLocal, xaml::DependencyProperty::UnsetValue));
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_data::BindingExpression^>(durationLocal));
        });
    }

} } } } } }
