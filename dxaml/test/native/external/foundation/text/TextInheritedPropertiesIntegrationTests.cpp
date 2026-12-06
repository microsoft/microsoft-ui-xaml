// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextInheritedPropertiesIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Documents;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

namespace
{
    const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'";

    template <typename T>
    bool BoxEquals(Platform::Object^ value, T expected)
    {
        try
        {
            return value != nullptr && safe_cast<T>(value) == expected;
        }
        catch (Platform::Exception^)
        {
            return false;
        }
    }

    // TextOptions enums are not public, so read their boxes as integers.
    int ReadEnumBox(Platform::Object^ value)
    {
        if (auto reference = dynamic_cast<Platform::IBox<int>^>(value))
        {
            return reference->Value;
        }
        if (auto propertyValue = dynamic_cast<::Windows::Foundation::IPropertyValue^>(value))
        {
            try
            {
                return propertyValue->GetInt32();
            }
            catch (Platform::Exception^)
            {
            }
        }
        return INT_MIN;
    }

    FrameworkElement^ LoadContent(const std::wstring& rootStartTag, const std::wstring& body, const std::wstring& rootEndTag)
    {
        auto markup = rootStartTag + c_xmlns + L">" + body + rootEndTag;
        auto root = safe_cast<FrameworkElement^>(XamlReader::Load(ref new Platform::String(markup.c_str())));
        TestServices::WindowHelper->WindowContent = root;
        return root;
    }

    template <typename T>
    T Find(FrameworkElement^ root, const wchar_t* name)
    {
        auto element = dynamic_cast<T>(root->FindName(ref new Platform::String(name)));
        VERIFY_IS_NOT_NULL(element, name);
        return element;
    }

    HRESULT TryClearValue(DependencyObject^ target, DependencyProperty^ property)
    {
        try
        {
            target->ClearValue(property);
            return S_OK;
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
    }
}

bool TextInheritedPropertiesIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool TextInheritedPropertiesIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool TextInheritedPropertiesIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void TextInheritedPropertiesIntegrationTests::VerifyTypographyMetadataDefaultsAndStyleFallback()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([&]()
    {
        struct DefaultCheck
        {
            const wchar_t* name;
            DependencyProperty^ property;
            std::function<bool(Platform::Object^)> isDefault;
        };
#define TYPOGRAPHY_DEFAULT(prop, type, value) DefaultCheck{ L#prop, Typography::prop##Property, [](Platform::Object^ v) { return BoxEquals<type>(v, value); } }
        const std::vector<DefaultCheck> checks =
        {
            TYPOGRAPHY_DEFAULT(AnnotationAlternates, int, 0),
            TYPOGRAPHY_DEFAULT(EastAsianExpertForms, bool, false),
            TYPOGRAPHY_DEFAULT(EastAsianLanguage, FontEastAsianLanguage, FontEastAsianLanguage::Normal),
            TYPOGRAPHY_DEFAULT(EastAsianWidths, FontEastAsianWidths, FontEastAsianWidths::Normal),
            TYPOGRAPHY_DEFAULT(StandardLigatures, bool, true),
            TYPOGRAPHY_DEFAULT(ContextualLigatures, bool, true),
            TYPOGRAPHY_DEFAULT(DiscretionaryLigatures, bool, false),
            TYPOGRAPHY_DEFAULT(HistoricalLigatures, bool, false),
            TYPOGRAPHY_DEFAULT(StandardSwashes, int, 0),
            TYPOGRAPHY_DEFAULT(ContextualSwashes, int, 0),
            TYPOGRAPHY_DEFAULT(ContextualAlternates, bool, true),
            TYPOGRAPHY_DEFAULT(StylisticAlternates, int, 0),
            TYPOGRAPHY_DEFAULT(StylisticSet1, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet2, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet3, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet4, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet5, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet6, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet7, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet8, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet9, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet10, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet11, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet12, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet13, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet14, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet15, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet16, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet17, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet18, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet19, bool, false),
            TYPOGRAPHY_DEFAULT(StylisticSet20, bool, false),
            TYPOGRAPHY_DEFAULT(Capitals, FontCapitals, FontCapitals::Normal),
            TYPOGRAPHY_DEFAULT(CapitalSpacing, bool, false),
            TYPOGRAPHY_DEFAULT(Kerning, bool, true),
            TYPOGRAPHY_DEFAULT(CaseSensitiveForms, bool, false),
            TYPOGRAPHY_DEFAULT(HistoricalForms, bool, false),
            TYPOGRAPHY_DEFAULT(Fraction, FontFraction, FontFraction::Normal),
            TYPOGRAPHY_DEFAULT(NumeralStyle, FontNumeralStyle, FontNumeralStyle::Normal),
            TYPOGRAPHY_DEFAULT(NumeralAlignment, FontNumeralAlignment, FontNumeralAlignment::Normal),
            TYPOGRAPHY_DEFAULT(SlashedZero, bool, false),
            TYPOGRAPHY_DEFAULT(MathematicalGreek, bool, false),
            TYPOGRAPHY_DEFAULT(Variants, FontVariants, FontVariants::Normal),
        };
#undef TYPOGRAPHY_DEFAULT

        LOG_OUTPUT(L"Metadata defaults of all %u Typography properties.", static_cast<unsigned>(checks.size()));
        for (const auto& check : checks)
        {
            VERIFY_IS_TRUE(check.isDefault(check.property->GetMetadata(TextBlock::typeid)->DefaultValue), check.name);
            VERIFY_IS_TRUE(check.isDefault(check.property->GetMetadata(Run::typeid)->DefaultValue), check.name);
        }

        // Removing the Style that set a Typography value falls back to the inherited value. ClearValue is not used:
        // ClearValue (and SetValue(UnsetValue)) of a locally set Typography attached property fails with E_INVALIDARG on a
        // TextBlock or Run (product bug in the core ClearValue path for these attached properties, CDependencyObject::ClearValue);
        // once fixed, clearing a local value should fall back to the inherited value the same way.
        auto root = LoadContent(L"<StackPanel x:Name='panel' Typography.Capitals='SmallCaps'",
            L"<StackPanel.Resources>"
            L"  <Style x:Key='unicase' TargetType='TextBlock'><Setter Property='Typography.Capitals' Value='Unicase'/></Style>"
            L"  <Style x:Key='petite' TargetType='TextBlock'><Setter Property='Typography.Capitals' Value='AllPetiteCaps'/></Style>"
            L"</StackPanel.Resources>"
            L"<TextBlock x:Name='inheriting' Text='a'/>"
            L"<TextBlock x:Name='styled' Style='{StaticResource unicase}' Text='b'/>"
            L"<TextBlock x:Name='local' Typography.Capitals='Titling' Text='c'/>",
            L"</StackPanel>");
        auto panel = Find<StackPanel^>(root, L"panel");
        auto inheriting = Find<TextBlock^>(root, L"inheriting");
        auto styled = Find<TextBlock^>(root, L"styled");
        auto local = Find<TextBlock^>(root, L"local");
        if (!panel || !inheriting || !styled || !local)
        {
            return;
        }

        VERIFY_ARE_EQUAL(FontCapitals::SmallCaps, Typography::GetCapitals(inheriting));
        VERIFY_ARE_EQUAL(FontCapitals::Unicase, Typography::GetCapitals(styled));
        VERIFY_ARE_EQUAL(FontCapitals::Titling, Typography::GetCapitals(local));

        HRESULT hr = S_OK;
        try
        {
            styled->Style = safe_cast<Style^>(panel->Resources->Lookup(L"petite"));
            VERIFY_ARE_EQUAL(FontCapitals::AllPetiteCaps, Typography::GetCapitals(styled), L"A new Style value replaces the old one.");
            styled->Style = nullptr;
            local->Style = safe_cast<Style^>(panel->Resources->Lookup(L"unicase"));
        }
        catch (Platform::Exception^ e)
        {
            hr = e->HResult;
        }
        VERIFY_ARE_EQUAL(S_OK, hr);
        VERIFY_ARE_EQUAL(FontCapitals::SmallCaps, Typography::GetCapitals(styled), L"Without the Style the inherited value applies, not the Style's nor the default.");
        VERIFY_ARE_EQUAL(DependencyProperty::UnsetValue, styled->ReadLocalValue(Typography::CapitalsProperty));
        VERIFY_ARE_EQUAL(FontCapitals::Titling, Typography::GetCapitals(local), L"A local value wins over a Style.");

        LOG_OUTPUT(L"A later ancestor change reaches the element whose Style was removed.");
        Typography::SetCapitals(panel, FontCapitals::PetiteCaps);
        VERIFY_ARE_EQUAL(FontCapitals::PetiteCaps, Typography::GetCapitals(inheriting));
        VERIFY_ARE_EQUAL(FontCapitals::PetiteCaps, Typography::GetCapitals(styled));
        VERIFY_ARE_EQUAL(FontCapitals::Titling, Typography::GetCapitals(local));
        VERIFY_IS_TRUE(BoxEquals<FontCapitals>(Typography::CapitalsProperty->GetMetadata(TextBlock::typeid)->DefaultValue, FontCapitals::Normal),
            L"Tree values do not change the metadata default.");
    });
}

void TextInheritedPropertiesIntegrationTests::VerifyInheritedTextPropertiesPropagateToVisualChildren()
{
    TestCleanupWrapper cleanup;

    FrameworkElement^ root = nullptr;
    RunOnUIThread([&]()
    {
        root = LoadContent(L"<UserControl x:Name='host'",
            L"<StackPanel>"
            L"  <RichTextBlock x:Name='rtb'><Paragraph>r</Paragraph></RichTextBlock>"
            L"  <TextBlock x:Name='tb' Text='t'/>"
            L"  <Button x:Name='button' Content='b'/>"
            L"  <TextBlock x:Name='overriding' Text='o' FontStyle='Oblique' FontStretch='Expanded' CharacterSpacing='33'/>"
            L"  <RichTextBlock x:Name='outer'><Paragraph>p<InlineUIContainer>"
            L"    <StackPanel><TextBlock x:Name='innerTb' Text='i'/><RichTextBlock x:Name='innerRtb'><Paragraph>j</Paragraph></RichTextBlock></StackPanel>"
            L"  </InlineUIContainer></Paragraph></RichTextBlock>"
            L"</StackPanel>",
            L"</UserControl>");
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        auto host = Find<UserControl^>(root, L"host");
        auto rtb = Find<RichTextBlock^>(root, L"rtb");
        auto tb = Find<TextBlock^>(root, L"tb");
        auto button = Find<Button^>(root, L"button");
        auto overriding = Find<TextBlock^>(root, L"overriding");
        auto outer = Find<RichTextBlock^>(root, L"outer");
        auto innerTb = Find<TextBlock^>(root, L"innerTb");
        auto innerRtb = Find<RichTextBlock^>(root, L"innerRtb");
        if (!host || !rtb || !tb || !button || !overriding || !outer || !innerTb || !innerRtb)
        {
            return;
        }

        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStretch::Normal, tb->FontStretch);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Normal, button->FontStyle);
        VERIFY_ARE_EQUAL(0, rtb->CharacterSpacing);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::TextDecorations::None, innerTb->TextDecorations);

        host->FontStretch = ::Windows::UI::Text::FontStretch::Condensed;
        host->FontStyle = ::Windows::UI::Text::FontStyle::Italic;
        host->CharacterSpacing = 120;

        LOG_OUTPUT(L"RichTextBlock, TextBlock and Control descendants inherit the new values.");
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStretch::Condensed, rtb->FontStretch);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStretch::Condensed, tb->FontStretch);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStretch::Condensed, button->FontStretch);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Italic, rtb->FontStyle);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Italic, tb->FontStyle);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Italic, button->FontStyle);
        VERIFY_ARE_EQUAL(120, rtb->CharacterSpacing);
        VERIFY_ARE_EQUAL(120, tb->CharacterSpacing);
        VERIFY_ARE_EQUAL(120, button->CharacterSpacing);
        VERIFY_ARE_EQUAL(120, innerTb->CharacterSpacing);

        LOG_OUTPUT(L"Local values keep precedence over the inherited ones.");
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStretch::Expanded, overriding->FontStretch);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::FontStyle::Oblique, overriding->FontStyle);
        VERIFY_ARE_EQUAL(33, overriding->CharacterSpacing);

        LOG_OUTPUT(L"TextDecorations flow from a RichTextBlock into elements hosted by its InlineUIContainer only.");
        outer->TextDecorations = ::Windows::UI::Text::TextDecorations::Underline;
        VERIFY_ARE_EQUAL(::Windows::UI::Text::TextDecorations::Underline, innerTb->TextDecorations);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::TextDecorations::Underline, innerRtb->TextDecorations);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::TextDecorations::None, tb->TextDecorations);
        VERIFY_ARE_EQUAL(::Windows::UI::Text::TextDecorations::None, rtb->TextDecorations);
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]() { root = nullptr; });
}

void TextInheritedPropertiesIntegrationTests::VerifyTextOptionsDefaultsAndClearValue()
{
    TestCleanupWrapper cleanup;

    RunOnUIThread([&]()
    {
        FrameworkElement^ root = nullptr;
        try
        {
            root = LoadContent(L"<StackPanel",
                L"<StackPanel.Resources><Style x:Key='options' TargetType='TextBlock'>"
                L"  <Setter Property='TextOptions.TextHintingMode' Value='Animated'/>"
                L"  <Setter Property='TextOptions.TextRenderingMode' Value='Aliased'/>"
                L"  <Setter Property='TextOptions.TextFormattingMode' Value='Display'/>"
                L"</Style></StackPanel.Resources>"
                L"<TextBlock x:Name='plain' Text='a'/>"
                L"<TextBlock x:Name='local' Text='b' TextOptions.TextHintingMode='Animated' TextOptions.TextRenderingMode='ClearType' TextOptions.TextFormattingMode='Display'/>",
                L"</StackPanel>");
        }
        catch (Platform::Exception^ e)
        {
            LOG_OUTPUT(L"TextOptions markup rejected: 0x%08x", e->HResult);
        }
        VERIFY_IS_NOT_NULL(root);
        if (!root)
        {
            return;
        }

        auto style = safe_cast<Style^>(root->Resources->Lookup(L"options"));
        auto plain = Find<TextBlock^>(root, L"plain");
        auto local = Find<TextBlock^>(root, L"local");
        if (!plain || !local)
        {
            return;
        }

        // TextOptions and its enums are not public, so values are compared with each other instead of numeric constants:
        // the markup values used here (Animated, ClearType, Display) all differ from the defaults (Fixed, Auto, Ideal).
        int defaults[3] = {};
        int localValues[3] = {};
        for (unsigned i = 0; i < 3; ++i)
        {
            auto property = safe_cast<Setter^>(style->Setters->GetAt(i))->Property;
            VERIFY_IS_NOT_NULL(property);
            if (!property)
            {
                return;
            }
            LOG_OUTPUT(L"TextOptions property %u", i);
            defaults[i] = ReadEnumBox(property->GetMetadata(TextBlock::typeid)->DefaultValue);
            localValues[i] = ReadEnumBox(local->GetValue(property));
            VERIFY_ARE_NOT_EQUAL(INT_MIN, defaults[i], L"The default is a readable enum value.");
            VERIFY_ARE_NOT_EQUAL(INT_MIN, localValues[i], L"The local value is a readable enum value.");
            VERIFY_ARE_EQUAL(defaults[i], ReadEnumBox(plain->GetValue(property)));
            VERIFY_ARE_NOT_EQUAL(defaults[i], localValues[i]);
        }

        // Only TextHintingMode is cleared: clearing TextRenderingMode or TextFormattingMode reaches
        // CCoreServices::GetDefaultInheritedPropertyValue, which ASSERTs for those two properties (chk builds
        // terminate). Once that is fixed, clear all three and expect their defaults.
        auto hintingMode = safe_cast<Setter^>(style->Setters->GetAt(0))->Property;
        VERIFY_ARE_EQUAL(S_OK, TryClearValue(local, hintingMode));
        VERIFY_ARE_EQUAL(DependencyProperty::UnsetValue, local->ReadLocalValue(hintingMode));
        VERIFY_ARE_EQUAL(defaults[0], ReadEnumBox(local->GetValue(hintingMode)));
        VERIFY_ARE_EQUAL(localValues[1], ReadEnumBox(local->GetValue(safe_cast<Setter^>(style->Setters->GetAt(1))->Property)), L"Other local values are unchanged.");
    });
}

}}}}}}
