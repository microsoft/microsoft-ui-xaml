// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "RichTextDocumentBridge.h"
#include "RichTextBlock.g.h"
#include "Block.g.h"
#include "Paragraph.g.h"
#include "Inline.g.h"
#include "Run.g.h"
#include "Span.g.h"
#include "Hyperlink.g.h"
#include "LineBreak.g.h"
#include "FontFamily.g.h"
#include "SolidColorBrush.g.h"
#include "StaticStore.h"

using namespace DirectUI;
using namespace DirectUISynonyms;

namespace
{
    constexpr double c_dipsPerPoint = 96.0 / 72.0;
    constexpr double c_pointsPerDip = 72.0 / 96.0;
    constexpr float c_undefinedFloatThreshold = -9999990.0f;

    struct ScopedUndoGroup
    {
        ctl::ComPtr<mut::ITextDocument> m_spDocument;
        bool m_active{ false };

        explicit ScopedUndoGroup(_In_ mut::ITextDocument* pDocument)
            : m_spDocument(pDocument)
        {
            if (m_spDocument && SUCCEEDED(m_spDocument->BeginUndoGroup()))
            {
                m_active = true;
            }
        }

        ~ScopedUndoGroup()
        {
            if (m_active && m_spDocument)
            {
                IGNOREHR(m_spDocument->EndUndoGroup());
            }
        }
    };

    struct InheritedCharacterFormat
    {
        bool hasFontFamily{ false };
        wrl_wrappers::HString fontFamilyName;
        bool hasFontSize{ false };
        double fontSize{ 0.0 };
        bool hasFontWeight{ false };
        wut::FontWeight fontWeight{ 400 };
        bool hasFontStyle{ false };
        wut::FontStyle fontStyle{ wut::FontStyle_Normal };
        bool hasFontStretch{ false };
        wut::FontStretch fontStretch{ wut::FontStretch_Normal };
        bool hasTextDecorations{ false };
        wut::TextDecorations textDecorations{ wut::TextDecorations_None };
        bool hasForeground{ false };
        wu::Color foregroundColor{};
        bool hasLanguage{ false };
        wrl_wrappers::HString language;
        bool hasLinkUri{ false };
        wrl_wrappers::HString linkUri;

        _Check_return_ HRESULT Clone(_Out_ InheritedCharacterFormat* pCopy) const
        {
            pCopy->hasFontFamily = hasFontFamily;
            if (hasFontFamily) { IFC_RETURN(pCopy->fontFamilyName.Set(fontFamilyName.Get())); }
            pCopy->hasFontSize = hasFontSize;
            pCopy->fontSize = fontSize;
            pCopy->hasFontWeight = hasFontWeight;
            pCopy->fontWeight = fontWeight;
            pCopy->hasFontStyle = hasFontStyle;
            pCopy->fontStyle = fontStyle;
            pCopy->hasFontStretch = hasFontStretch;
            pCopy->fontStretch = fontStretch;
            pCopy->hasTextDecorations = hasTextDecorations;
            pCopy->textDecorations = textDecorations;
            pCopy->hasForeground = hasForeground;
            pCopy->foregroundColor = foregroundColor;
            pCopy->hasLanguage = hasLanguage;
            if (hasLanguage) { IFC_RETURN(pCopy->language.Set(language.Get())); }
            pCopy->hasLinkUri = hasLinkUri;
            if (hasLinkUri) { IFC_RETURN(pCopy->linkUri.Set(linkUri.Get())); }
            return S_OK;
        }
    };

    bool IsValidFloatValue(float value)
    {
        return value > c_undefinedFloatThreshold;
    }

    bool ColorsEqual(const wu::Color& a, const wu::Color& b)
    {
        return a.A == b.A && a.R == b.R && a.G == b.G && a.B == b.B;
    }

    xaml::TextAlignment MapParagraphAlignmentToTextAlignment(mut::ParagraphAlignment alignment)
    {
        switch (alignment)
        {
            case mut::ParagraphAlignment_Center: return xaml::TextAlignment_Center;
            case mut::ParagraphAlignment_Right: return xaml::TextAlignment_Right;
            case mut::ParagraphAlignment_Justify: return xaml::TextAlignment_Justify;
            case mut::ParagraphAlignment_Left: return xaml::TextAlignment_Left;
            default: return xaml::TextAlignment_DetectFromContent;
        }
    }

    mut::ParagraphAlignment MapTextAlignmentToParagraphAlignment(xaml::TextAlignment alignment)
    {
        switch (alignment)
        {
            case xaml::TextAlignment_Center: return mut::ParagraphAlignment_Center;
            case xaml::TextAlignment_Right: return mut::ParagraphAlignment_Right;
            case xaml::TextAlignment_Justify: return mut::ParagraphAlignment_Justify;
            case xaml::TextAlignment_Left: return mut::ParagraphAlignment_Left;
            default: return mut::ParagraphAlignment_Undefined;
        }
    }

    _Check_return_ HRESULT ApplyCharacterFormatToRun(
        _In_ mut::ITextCharacterFormat* pCharFormat,
        _In_ bool hasDefaultForeground,
        _In_ const wu::Color& defaultForeground,
        _In_ xaml_media::IFontFamilyFactory* pFontFamilyFactory,
        _In_ DirectUI::Run* pRun)
    {
        wrl_wrappers::HString fontName;
        if (SUCCEEDED(pCharFormat->get_Name(fontName.ReleaseAndGetAddressOf())) &&
            fontName.Get() != nullptr &&
            WindowsGetStringLen(fontName.Get()) > 0)
        {
            ctl::ComPtr<xaml_media::IFontFamily> spFontFamily;
            if (SUCCEEDED(pFontFamilyFactory->CreateInstanceWithName(fontName.Get(), nullptr, nullptr, &spFontFamily)) && spFontFamily)
            {
                IFC_RETURN(pRun->put_FontFamily(spFontFamily.Get()));
            }
        }

        FLOAT fontSizePoints = 0.0f;
        if (SUCCEEDED(pCharFormat->get_Size(&fontSizePoints)) && fontSizePoints > 0.0f)
        {
            IFC_RETURN(pRun->put_FontSize(static_cast<DOUBLE>(fontSizePoints) * c_dipsPerPoint));
        }

        INT32 weight = 0;
        mut::FormatEffect boldEffect = mut::FormatEffect_Undefined;
        if (SUCCEEDED(pCharFormat->get_Weight(&weight)) && weight > 0 && weight <= 999)
        {
            wut::FontWeight fw{};
            fw.Weight = static_cast<UINT16>(weight);
            IFC_RETURN(pRun->put_FontWeight(fw));
        }
        else if (SUCCEEDED(pCharFormat->get_Bold(&boldEffect)) &&
            (boldEffect == mut::FormatEffect_On || boldEffect == mut::FormatEffect_Off))
        {
            wut::FontWeight fw{ boldEffect == mut::FormatEffect_On ? static_cast<UINT16>(700) : static_cast<UINT16>(400) };
            IFC_RETURN(pRun->put_FontWeight(fw));
        }

        mut::FormatEffect italicEffect = mut::FormatEffect_Undefined;
        const bool hasItalic = SUCCEEDED(pCharFormat->get_Italic(&italicEffect)) &&
            (italicEffect == mut::FormatEffect_On || italicEffect == mut::FormatEffect_Off);
        wut::FontStyle fontStyle = wut::FontStyle_Normal;
        const bool hasFontStyle = SUCCEEDED(pCharFormat->get_FontStyle(&fontStyle)) &&
            (fontStyle == wut::FontStyle_Normal || fontStyle == wut::FontStyle_Italic || fontStyle == wut::FontStyle_Oblique);
        if (hasItalic && italicEffect == mut::FormatEffect_On)
        {
            IFC_RETURN(pRun->put_FontStyle(wut::FontStyle_Italic));
        }
        else if (hasFontStyle)
        {
            IFC_RETURN(pRun->put_FontStyle(fontStyle));
        }
        else if (hasItalic)
        {
            IFC_RETURN(pRun->put_FontStyle(wut::FontStyle_Normal));
        }

        wut::FontStretch fontStretch = wut::FontStretch_Undefined;
        if (SUCCEEDED(pCharFormat->get_FontStretch(&fontStretch)) &&
            fontStretch >= wut::FontStretch_UltraCondensed &&
            fontStretch <= wut::FontStretch_UltraExpanded)
        {
            IFC_RETURN(pRun->put_FontStretch(fontStretch));
        }

        wut::TextDecorations decorations = wut::TextDecorations_None;
        bool hasDecorationInfo = false;
        mut::UnderlineType underline = mut::UnderlineType_Undefined;
        if (SUCCEEDED(pCharFormat->get_Underline(&underline)) && underline != mut::UnderlineType_Undefined)
        {
            hasDecorationInfo = true;
            if (underline != mut::UnderlineType_None)
            {
                decorations |= wut::TextDecorations_Underline;
            }
        }

        mut::FormatEffect strikethrough = mut::FormatEffect_Undefined;
        if (SUCCEEDED(pCharFormat->get_Strikethrough(&strikethrough)) &&
            (strikethrough == mut::FormatEffect_On || strikethrough == mut::FormatEffect_Off))
        {
            hasDecorationInfo = true;
            if (strikethrough == mut::FormatEffect_On)
            {
                decorations |= wut::TextDecorations_Strikethrough;
            }
        }

        if (hasDecorationInfo)
        {
            IFC_RETURN(pRun->put_TextDecorations(decorations));
        }

        // Copy Foreground only when it differs from the document's default theme color.
        wu::Color foregroundColor{};
        if (SUCCEEDED(pCharFormat->get_ForegroundColor(&foregroundColor)) &&
            foregroundColor.A > 0 &&
            !(hasDefaultForeground && ColorsEqual(foregroundColor, defaultForeground)))
        {
            ctl::ComPtr<SolidColorBrush> spBrush;
            IFC_RETURN(ctl::make<SolidColorBrush>(&spBrush));
            IFC_RETURN(spBrush->put_Color(foregroundColor));
            IFC_RETURN(pRun->put_Foreground(spBrush.Get()));
        }

        wrl_wrappers::HString languageTag;
        if (SUCCEEDED(pCharFormat->get_LanguageTag(languageTag.ReleaseAndGetAddressOf())) &&
            languageTag.Get() != nullptr &&
            WindowsGetStringLen(languageTag.Get()) > 0)
        {
            IFC_RETURN(pRun->put_Language(languageTag.Get()));
        }

        return S_OK;
    }

    _Check_return_ HRESULT ApplyParagraphFormatToParagraph(
        _In_ mut::ITextParagraphFormat* pParaFormat,
        _In_ DirectUI::Paragraph* pParagraph)
    {
        mut::ParagraphAlignment alignment = mut::ParagraphAlignment_Undefined;
        if (SUCCEEDED(pParaFormat->get_Alignment(&alignment)) &&
            alignment != mut::ParagraphAlignment_Undefined)
        {
            IFC_RETURN(pParagraph->put_TextAlignment(MapParagraphAlignmentToTextAlignment(alignment)));
        }

        FLOAT firstLineIndent = 0.0f;
        if (SUCCEEDED(pParaFormat->get_FirstLineIndent(&firstLineIndent)) &&
            IsValidFloatValue(firstLineIndent) &&
            firstLineIndent != 0.0f)
        {
            IFC_RETURN(pParagraph->put_TextIndent(static_cast<DOUBLE>(firstLineIndent) * c_dipsPerPoint));
        }

        FLOAT leftIndent = 0.0f;
        FLOAT rightIndent = 0.0f;
        FLOAT spaceBefore = 0.0f;
        FLOAT spaceAfter = 0.0f;
        const bool hasLeft = SUCCEEDED(pParaFormat->get_LeftIndent(&leftIndent)) && IsValidFloatValue(leftIndent) && leftIndent > 0.0f;
        const bool hasRight = SUCCEEDED(pParaFormat->get_RightIndent(&rightIndent)) && IsValidFloatValue(rightIndent) && rightIndent > 0.0f;
        const bool hasBefore = SUCCEEDED(pParaFormat->get_SpaceBefore(&spaceBefore)) && IsValidFloatValue(spaceBefore) && spaceBefore > 0.0f;
        const bool hasAfter = SUCCEEDED(pParaFormat->get_SpaceAfter(&spaceAfter)) && IsValidFloatValue(spaceAfter) && spaceAfter > 0.0f;

        if (hasLeft || hasRight || hasBefore || hasAfter)
        {
            xaml::Thickness margin{};
            margin.Left = hasLeft ? static_cast<DOUBLE>(leftIndent) * c_dipsPerPoint : 0.0;
            margin.Top = hasBefore ? static_cast<DOUBLE>(spaceBefore) * c_dipsPerPoint : 0.0;
            margin.Right = hasRight ? static_cast<DOUBLE>(rightIndent) * c_dipsPerPoint : 0.0;
            margin.Bottom = hasAfter ? static_cast<DOUBLE>(spaceAfter) * c_dipsPerPoint : 0.0;
            IFC_RETURN(pParagraph->put_Margin(margin));
        }

        mut::LineSpacingRule lineSpacingRule = mut::LineSpacingRule_Undefined;
        FLOAT lineSpacing = 0.0f;
        if (SUCCEEDED(pParaFormat->get_LineSpacingRule(&lineSpacingRule)) &&
            (lineSpacingRule == mut::LineSpacingRule_Exactly || lineSpacingRule == mut::LineSpacingRule_AtLeast) &&
            SUCCEEDED(pParaFormat->get_LineSpacing(&lineSpacing)) &&
            lineSpacing > 0.0f)
        {
            IFC_RETURN(pParagraph->put_LineHeight(static_cast<DOUBLE>(lineSpacing) * c_dipsPerPoint));
        }

        return S_OK;
    }

    _Check_return_ HRESULT CreateParagraphForPosition(
        _In_ mut::ITextDocument* pDocument,
        _In_ INT32 position,
        _Outptr_ DirectUI::Paragraph** ppParagraph,
        _Outptr_ wfc::IVector<xaml_docs::Inline*>** ppInlines)
    {
        ctl::ComPtr<DirectUI::Paragraph> spParagraph;
        IFC_RETURN(ctl::make<DirectUI::Paragraph>(&spParagraph));

        ctl::ComPtr<mut::ITextRange> spParaRange;
        IFC_RETURN(pDocument->GetRange(position, position, &spParaRange));
        ctl::ComPtr<mut::ITextParagraphFormat> spParaFormat;
        IFC_RETURN(spParaRange->get_ParagraphFormat(&spParaFormat));
        IFC_RETURN(ApplyParagraphFormatToParagraph(spParaFormat.Get(), spParagraph.Get()));

        IFC_RETURN(spParagraph->get_Inlines(ppInlines));
        *ppParagraph = spParagraph.Detach();
        return S_OK;
    }

    _Check_return_ HRESULT AppendFormattedSegment(
        _In_reads_(segmentLength) const WCHAR* pSegmentText,
        _In_ UINT32 segmentLength,
        _In_ mut::ITextCharacterFormat* pCharFormat,
        _In_ bool hasDefaultForeground,
        _In_ const wu::Color& defaultForeground,
        _In_opt_ HSTRING linkText,
        _In_ xaml_media::IFontFamilyFactory* pFontFamilyFactory,
        _In_ wfc::IVector<xaml_docs::Inline*>* pInlines)
    {
        if (segmentLength == 0)
        {
            return S_OK;
        }

        ctl::ComPtr<DirectUI::Run> spRun;
        IFC_RETURN(ctl::make<DirectUI::Run>(&spRun));

        wrl_wrappers::HString textHString;
        IFC_RETURN(textHString.Set(pSegmentText, segmentLength));
        IFC_RETURN(spRun->put_Text(textHString.Get()));
        IFC_RETURN(ApplyCharacterFormatToRun(pCharFormat, hasDefaultForeground, defaultForeground, pFontFamilyFactory, spRun.Get()));

        if (linkText != nullptr && WindowsGetStringLen(linkText) > 0)
        {
            UINT32 rawLen = 0;
            const WCHAR* rawStr = WindowsGetStringRawBuffer(linkText, &rawLen);
            UINT32 startIdx = 0;
            UINT32 trimmedLen = rawLen;
            if (trimmedLen >= 2 && rawStr[0] == L'"' && rawStr[trimmedLen - 1] == L'"')
            {
                startIdx = 1;
                trimmedLen -= 2;
            }

            if (trimmedLen > 0)
            {
                wrl_wrappers::HString uriHString;
                IFC_RETURN(uriHString.Set(rawStr + startIdx, trimmedLen));

                ctl::ComPtr<wf::IUriRuntimeClassFactory> spUriFactory;
                ctl::ComPtr<wf::IUriRuntimeClass> spUri;
                if (SUCCEEDED(StaticStore::GetUriFactory(&spUriFactory)) &&
                    spUriFactory &&
                    SUCCEEDED(spUriFactory->CreateUri(uriHString.Get(), &spUri)) &&
                    spUri)
                {
                    ctl::ComPtr<DirectUI::Hyperlink> spHyperlink;
                    IFC_RETURN(ctl::make<DirectUI::Hyperlink>(&spHyperlink));
                    IFC_RETURN(spHyperlink->put_NavigateUri(spUri.Get()));

                    ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spLinkInlines;
                    IFC_RETURN(spHyperlink->get_Inlines(&spLinkInlines));
                    IFC_RETURN(spLinkInlines->Append(spRun.Get()));
                    IFC_RETURN(pInlines->Append(spHyperlink.Get()));
                    return S_OK;
                }
            }
        }

        IFC_RETURN(pInlines->Append(spRun.Get()));
        return S_OK;
    }

    _Check_return_ HRESULT SeedFormatFromRichTextBlock(
        _In_ RichTextBlock* pRichTextBlock,
        _Inout_ InheritedCharacterFormat* pFormat)
    {
        CDependencyObject* pCoreDO = pRichTextBlock->GetHandle();

        ctl::ComPtr<xaml_media::IFontFamily> spFontFamily;
        if (SUCCEEDED(pRichTextBlock->get_FontFamily(&spFontFamily)) && spFontFamily)
        {
            wrl_wrappers::HString source;
            if (SUCCEEDED(spFontFamily->get_Source(source.ReleaseAndGetAddressOf())) &&
                source.Get() != nullptr &&
                WindowsGetStringLen(source.Get()) > 0)
            {
                pFormat->hasFontFamily = true;
                IFC_RETURN(pFormat->fontFamilyName.Set(source.Get()));
            }
        }

        DOUBLE fontSize = 0.0;
        if (SUCCEEDED(pRichTextBlock->get_FontSize(&fontSize)) && fontSize > 0.0)
        {
            pFormat->hasFontSize = true;
            pFormat->fontSize = fontSize;
        }

        wut::FontWeight fontWeight{};
        if (SUCCEEDED(pRichTextBlock->get_FontWeight(&fontWeight)) && fontWeight.Weight > 0)
        {
            pFormat->hasFontWeight = true;
            pFormat->fontWeight = fontWeight;
        }

        wut::FontStyle fontStyle = wut::FontStyle_Normal;
        if (SUCCEEDED(pRichTextBlock->get_FontStyle(&fontStyle)))
        {
            pFormat->hasFontStyle = true;
            pFormat->fontStyle = fontStyle;
        }

        wut::FontStretch fontStretch = wut::FontStretch_Normal;
        if (SUCCEEDED(pRichTextBlock->get_FontStretch(&fontStretch)) &&
            fontStretch >= wut::FontStretch_UltraCondensed &&
            fontStretch <= wut::FontStretch_UltraExpanded)
        {
            pFormat->hasFontStretch = true;
            pFormat->fontStretch = fontStretch;
        }

        wut::TextDecorations decorations = wut::TextDecorations_None;
        if (SUCCEEDED(pRichTextBlock->get_TextDecorations(&decorations)))
        {
            pFormat->hasTextDecorations = true;
            pFormat->textDecorations = decorations;
        }

        wrl_wrappers::HString language;
        if (SUCCEEDED(pRichTextBlock->get_Language(language.ReleaseAndGetAddressOf())) &&
            language.Get() != nullptr &&
            WindowsGetStringLen(language.Get()) > 0)
        {
            pFormat->hasLanguage = true;
            IFC_RETURN(pFormat->language.Set(language.Get()));
        }

        // Copy Foreground only if explicitly set on the RichTextBlock (never bake a theme default color).
        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::RichTextBlock_Foreground))
        {
            ctl::ComPtr<xaml_media::IBrush> spBrush;
            IFC_RETURN(pRichTextBlock->get_Foreground(&spBrush));
            if (spBrush)
            {
                ctl::ComPtr<xaml_media::ISolidColorBrush> spSolidBrush;
                if (SUCCEEDED(spBrush.As(&spSolidBrush)) && spSolidBrush)
                {
                    wu::Color color{};
                    IFC_RETURN(spSolidBrush->get_Color(&color));
                    pFormat->hasForeground = true;
                    pFormat->foregroundColor = color;
                }
            }
        }

        return S_OK;
    }

    _Check_return_ HRESULT MergeTextElementFormat(
        _In_ xaml_docs::ITextElement* pTextElement,
        _Inout_ InheritedCharacterFormat* pFormat)
    {
        ctl::ComPtr<DependencyObject> spDO;
        IFC_RETURN(ctl::do_query_interface(spDO, pTextElement));
        CDependencyObject* pCoreDO = spDO->GetHandle();

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontFamily))
        {
            ctl::ComPtr<xaml_media::IFontFamily> spFontFamily;
            IFC_RETURN(pTextElement->get_FontFamily(&spFontFamily));
            if (spFontFamily)
            {
                wrl_wrappers::HString source;
                IFC_RETURN(spFontFamily->get_Source(source.ReleaseAndGetAddressOf()));
                if (source.Get() != nullptr && WindowsGetStringLen(source.Get()) > 0)
                {
                    pFormat->hasFontFamily = true;
                    IFC_RETURN(pFormat->fontFamilyName.Set(source.Get()));
                }
            }
        }

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontSize))
        {
            DOUBLE fontSize = 0.0;
            IFC_RETURN(pTextElement->get_FontSize(&fontSize));
            if (fontSize > 0.0)
            {
                pFormat->hasFontSize = true;
                pFormat->fontSize = fontSize;
            }
        }

        // Bold, Italic, and Underline constructors already set these properties,
        // so reading the effective property values preserves both defaults and explicit resets.
        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontWeight))
        {
            wut::FontWeight fontWeight{};
            IFC_RETURN(pTextElement->get_FontWeight(&fontWeight));
            pFormat->hasFontWeight = true;
            pFormat->fontWeight = fontWeight;
        }

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontStyle))
        {
            wut::FontStyle fontStyle = wut::FontStyle_Normal;
            IFC_RETURN(pTextElement->get_FontStyle(&fontStyle));
            pFormat->hasFontStyle = true;
            pFormat->fontStyle = fontStyle;
        }

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_FontStretch))
        {
            wut::FontStretch fontStretch = wut::FontStretch_Normal;
            IFC_RETURN(pTextElement->get_FontStretch(&fontStretch));
            pFormat->hasFontStretch = true;
            pFormat->fontStretch = fontStretch;
        }

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_TextDecorations))
        {
            wut::TextDecorations decorations = wut::TextDecorations_None;
            IFC_RETURN(pTextElement->get_TextDecorations(&decorations));
            pFormat->hasTextDecorations = true;
            pFormat->textDecorations = decorations;
        }

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_Foreground))
        {
            ctl::ComPtr<xaml_media::IBrush> spBrush;
            IFC_RETURN(pTextElement->get_Foreground(&spBrush));
            if (spBrush)
            {
                ctl::ComPtr<xaml_media::ISolidColorBrush> spSolidBrush;
                if (SUCCEEDED(spBrush.As(&spSolidBrush)) && spSolidBrush)
                {
                    wu::Color color{};
                    IFC_RETURN(spSolidBrush->get_Color(&color));
                    pFormat->hasForeground = true;
                    pFormat->foregroundColor = color;
                }
            }
        }

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::TextElement_Language))
        {
            wrl_wrappers::HString language;
            IFC_RETURN(pTextElement->get_Language(language.ReleaseAndGetAddressOf()));
            if (language.Get() != nullptr && WindowsGetStringLen(language.Get()) > 0)
            {
                pFormat->hasLanguage = true;
                IFC_RETURN(pFormat->language.Set(language.Get()));
            }
        }

        ctl::ComPtr<xaml_docs::IHyperlink> spHyperlink;
        if (SUCCEEDED(ctl::do_query_interface(spHyperlink, pTextElement)) && spHyperlink)
        {
            ctl::ComPtr<wf::IUriRuntimeClass> spUri;
            if (SUCCEEDED(spHyperlink->get_NavigateUri(&spUri)) && spUri)
            {
                wrl_wrappers::HString absoluteUri;
                if (SUCCEEDED(spUri->get_AbsoluteUri(absoluteUri.ReleaseAndGetAddressOf())) &&
                    absoluteUri.Get() != nullptr &&
                    WindowsGetStringLen(absoluteUri.Get()) > 0)
                {
                    pFormat->hasLinkUri = true;
                    IFC_RETURN(pFormat->linkUri.Set(absoluteUri.Get()));
                }
            }
        }

        return S_OK;
    }

    _Check_return_ HRESULT ApplyInheritedFormatToRange(
        _In_ mut::ITextDocument* pDocument,
        _In_ const InheritedCharacterFormat& format,
        _In_ mut::ITextRange* pRange)
    {
        ctl::ComPtr<mut::ITextCharacterFormat> spCharFormat;
        IFC_RETURN(pRange->get_CharacterFormat(&spCharFormat));

        // Reset to the document's default character format so formatting from
        // the preceding run does not bleed into newly inserted text.
        ctl::ComPtr<mut::ITextCharacterFormat> spDefaultFormat;
        if (SUCCEEDED(pDocument->GetDefaultCharacterFormat(&spDefaultFormat)) && spDefaultFormat)
        {
            IGNOREHR(spCharFormat->SetClone(spDefaultFormat.Get()));
        }

        if (format.hasFontFamily)
        {
            IFC_RETURN(spCharFormat->put_Name(format.fontFamilyName.Get()));
        }

        if (format.hasFontSize && format.fontSize > 0.0)
        {
            IFC_RETURN(spCharFormat->put_Size(static_cast<FLOAT>(format.fontSize * c_pointsPerDip)));
        }

        // Apply numeric weight directly without a trailing put_Bold call so
        // intermediate weights (e.g., SemiBold 600, Black 900) are preserved.
        if (format.hasFontWeight)
        {
            IFC_RETURN(spCharFormat->put_Weight(static_cast<INT32>(format.fontWeight.Weight)));
        }

        if (format.hasFontStyle)
        {
            IFC_RETURN(spCharFormat->put_FontStyle(format.fontStyle));
            IFC_RETURN(spCharFormat->put_Italic(
                (format.fontStyle == wut::FontStyle_Italic || format.fontStyle == wut::FontStyle_Oblique)
                ? mut::FormatEffect_On
                : mut::FormatEffect_Off));
        }

        if (format.hasFontStretch)
        {
            IFC_RETURN(spCharFormat->put_FontStretch(format.fontStretch));
        }

        if (format.hasTextDecorations)
        {
            const bool hasUnderline = (format.textDecorations & wut::TextDecorations_Underline) != 0;
            const bool hasStrikethrough = (format.textDecorations & wut::TextDecorations_Strikethrough) != 0;
            IFC_RETURN(spCharFormat->put_Underline(hasUnderline ? mut::UnderlineType_Single : mut::UnderlineType_None));
            IFC_RETURN(spCharFormat->put_Strikethrough(hasStrikethrough ? mut::FormatEffect_On : mut::FormatEffect_Off));
        }

        if (format.hasForeground)
        {
            IFC_RETURN(spCharFormat->put_ForegroundColor(format.foregroundColor));
        }

        if (format.hasLanguage)
        {
            IFC_RETURN(spCharFormat->put_LanguageTag(format.language.Get()));
        }

        if (format.hasLinkUri)
        {
            UINT32 uriLen = 0;
            const WCHAR* uriRaw = WindowsGetStringRawBuffer(format.linkUri.Get(), &uriLen);
            std::wstring quotedUri;
            quotedUri.reserve(uriLen + 2);
            quotedUri.push_back(L'"');
            quotedUri.append(uriRaw, uriLen);
            quotedUri.push_back(L'"');

            wrl_wrappers::HString quotedHString;
            IFC_RETURN(quotedHString.Set(quotedUri.c_str(), static_cast<UINT32>(quotedUri.size())));
            IGNOREHR(pRange->put_Link(quotedHString.Get()));
        }

        return S_OK;
    }

    _Check_return_ HRESULT AdvanceCursorToRangeEnd(
        _In_ mut::ITextRange* pSourceRange,
        _In_ mut::ITextRange* pCursorRange)
    {
        INT32 liveEnd = 0;
        IFC_RETURN(pSourceRange->get_EndPosition(&liveEnd));
        IFC_RETURN(pCursorRange->SetRange(liveEnd, liveEnd));
        return S_OK;
    }

    _Check_return_ HRESULT WriteInlinesToDocument(
        _In_ wfc::IVector<xaml_docs::Inline*>* pInlines,
        _In_ const InheritedCharacterFormat& parentFormat,
        _In_ mut::ITextDocument* pDocument,
        _In_ mut::ITextRange* pCursorRange)
    {
        UINT32 count = 0;
        IFC_RETURN(pInlines->get_Size(&count));

        for (UINT32 i = 0; i < count; ++i)
        {
            ctl::ComPtr<xaml_docs::IInline> spInline;
            IFC_RETURN(pInlines->GetAt(i, &spInline));
            if (!spInline)
            {
                continue;
            }

            ctl::ComPtr<xaml_docs::IRun> spRun;
            if (SUCCEEDED(spInline.As(&spRun)) && spRun)
            {
                wrl_wrappers::HString runText;
                IFC_RETURN(spRun->get_Text(runText.ReleaseAndGetAddressOf()));
                if (WindowsGetStringLen(runText.Get()) > 0)
                {
                    InheritedCharacterFormat runFormat;
                    IFC_RETURN(parentFormat.Clone(&runFormat));

                    ctl::ComPtr<xaml_docs::ITextElement> spTextElement;
                    IFC_RETURN(spInline.As(&spTextElement));
                    IFC_RETURN(MergeTextElementFormat(spTextElement.Get(), &runFormat));

                    // Use a live cloned range across SetText and formatting/put_Link so
                    // synchronous TextChanging edits or hyperlink field codes never desync offsets.
                    ctl::ComPtr<mut::ITextRange> spRunRange;
                    IFC_RETURN(pCursorRange->GetClone(&spRunRange));
                    IFC_RETURN(spRunRange->SetText(mut::TextSetOptions_None, runText.Get()));
                    IFC_RETURN(ApplyInheritedFormatToRange(pDocument, runFormat, spRunRange.Get()));
                    IFC_RETURN(AdvanceCursorToRangeEnd(spRunRange.Get(), pCursorRange));
                }
                continue;
            }

            ctl::ComPtr<xaml_docs::ILineBreak> spLineBreak;
            if (SUCCEEDED(spInline.As(&spLineBreak)) && spLineBreak)
            {
                ctl::ComPtr<mut::ITextRange> spBreakRange;
                IFC_RETURN(pCursorRange->GetClone(&spBreakRange));
                wrl_wrappers::HStringReference softBreak(L"\v");
                IFC_RETURN(spBreakRange->SetText(mut::TextSetOptions_None, softBreak.Get()));
                IFC_RETURN(AdvanceCursorToRangeEnd(spBreakRange.Get(), pCursorRange));
                continue;
            }

            ctl::ComPtr<xaml_docs::ISpan> spSpan;
            if (SUCCEEDED(spInline.As(&spSpan)) && spSpan)
            {
                InheritedCharacterFormat spanFormat;
                IFC_RETURN(parentFormat.Clone(&spanFormat));

                ctl::ComPtr<xaml_docs::ITextElement> spTextElement;
                IFC_RETURN(spInline.As(&spTextElement));
                IFC_RETURN(MergeTextElementFormat(spTextElement.Get(), &spanFormat));

                ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spChildInlines;
                IFC_RETURN(spSpan->get_Inlines(&spChildInlines));
                if (spChildInlines)
                {
                    IFC_RETURN(WriteInlinesToDocument(spChildInlines.Get(), spanFormat, pDocument, pCursorRange));
                }
                continue;
            }
        }

        return S_OK;
    }

    _Check_return_ HRESULT ApplyBlockParagraphFormatToRange(
        _In_ mut::ITextDocument* pDocument,
        _In_ xaml_docs::IBlock* pBlock,
        _In_opt_ xaml_docs::IParagraph* pParagraph,
        _In_opt_ RichTextBlock* pSourceRoot,
        _In_ mut::ITextRange* pRange,
        _In_ bool resetToDefault)
    {
        ctl::ComPtr<DependencyObject> spDO;
        IFC_RETURN(ctl::do_query_interface(spDO, pBlock));
        CDependencyObject* pCoreDO = spDO->GetHandle();

        ctl::ComPtr<mut::ITextParagraphFormat> spParaFormat;
        IFC_RETURN(pRange->get_ParagraphFormat(&spParaFormat));

        if (resetToDefault)
        {
            ctl::ComPtr<mut::ITextParagraphFormat> spDefaultParaFormat;
            if (SUCCEEDED(pDocument->GetDefaultParagraphFormat(&spDefaultParaFormat)) && spDefaultParaFormat)
            {
                IGNOREHR(spParaFormat->SetClone(spDefaultParaFormat.Get()));
            }
        }

        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::Block_TextAlignment))
        {
            xaml::TextAlignment alignment = xaml::TextAlignment_DetectFromContent;
            IFC_RETURN(pBlock->get_TextAlignment(&alignment));
            const auto mapped = MapTextAlignmentToParagraphAlignment(alignment);
            if (mapped != mut::ParagraphAlignment_Undefined)
            {
                IFC_RETURN(spParaFormat->put_Alignment(mapped));
            }
        }
        else if (pSourceRoot && !pSourceRoot->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::RichTextBlock_TextAlignment))
        {
            xaml::TextAlignment alignment = xaml::TextAlignment_DetectFromContent;
            IFC_RETURN(pSourceRoot->get_TextAlignment(&alignment));
            const auto mapped = MapTextAlignmentToParagraphAlignment(alignment);
            if (mapped != mut::ParagraphAlignment_Undefined)
            {
                IFC_RETURN(spParaFormat->put_Alignment(mapped));
            }
        }

        FLOAT firstLineIndentPts = 0.0f;
        bool hasIndents = false;
        if (pParagraph && !pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::Paragraph_TextIndent))
        {
            DOUBLE textIndent = 0.0;
            IFC_RETURN(pParagraph->get_TextIndent(&textIndent));
            firstLineIndentPts = static_cast<FLOAT>(textIndent * c_pointsPerDip);
            hasIndents = true;
        }
        else if (pSourceRoot && !pSourceRoot->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::RichTextBlock_TextIndent))
        {
            DOUBLE textIndent = 0.0;
            IFC_RETURN(pSourceRoot->get_TextIndent(&textIndent));
            firstLineIndentPts = static_cast<FLOAT>(textIndent * c_pointsPerDip);
            hasIndents = true;
        }

        FLOAT leftIndentPts = 0.0f;
        FLOAT rightIndentPts = 0.0f;
        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::Block_Margin))
        {
            xaml::Thickness margin{};
            IFC_RETURN(pBlock->get_Margin(&margin));
            leftIndentPts = static_cast<FLOAT>(std::max(0.0, margin.Left) * c_pointsPerDip);
            rightIndentPts = static_cast<FLOAT>(std::max(0.0, margin.Right) * c_pointsPerDip);
            hasIndents = true;

            IFC_RETURN(spParaFormat->put_SpaceBefore(static_cast<FLOAT>(std::max(0.0, margin.Top) * c_pointsPerDip)));
            IFC_RETURN(spParaFormat->put_SpaceAfter(static_cast<FLOAT>(std::max(0.0, margin.Bottom) * c_pointsPerDip)));
        }

        if (hasIndents)
        {
            IFC_RETURN(spParaFormat->SetIndents(firstLineIndentPts, leftIndentPts, rightIndentPts));
        }

        DOUBLE lineHeight = 0.0;
        if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::Block_LineHeight))
        {
            IFC_RETURN(pBlock->get_LineHeight(&lineHeight));
        }
        else if (pSourceRoot && !pSourceRoot->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::RichTextBlock_LineHeight))
        {
            IFC_RETURN(pSourceRoot->get_LineHeight(&lineHeight));
        }

        if (lineHeight > 0.0)
        {
            IFC_RETURN(spParaFormat->SetLineSpacing(
                mut::LineSpacingRule_Exactly,
                static_cast<FLOAT>(lineHeight * c_pointsPerDip)));
        }

        return S_OK;
    }

    bool IsCharParagraphBreak(_In_ mut::ITextDocument* pDocument, _In_ INT32 charPos)
    {
        ctl::ComPtr<mut::ITextRange> spCharRange;
        if (FAILED(pDocument->GetRange(charPos, charPos + 1, &spCharRange)) || !spCharRange)
        {
            return false;
        }
        wrl_wrappers::HString chStr;
        if (FAILED(spCharRange->GetText(mut::TextGetOptions_None, chStr.ReleaseAndGetAddressOf())))
        {
            return false;
        }
        UINT32 len = 0;
        const WCHAR* raw = WindowsGetStringRawBuffer(chStr.Get(), &len);
        return len > 0 && (raw[0] == L'\r' || raw[0] == L'\n');
    }
}

namespace DirectUI
{
    namespace RichTextDocumentBridge
    {
        _Check_return_ HRESULT GetDocumentLength(
            _In_ mut::ITextDocument* pDocument,
            _Out_ INT32* pLength)
        {
            IFCPTR_RETURN(pDocument);
            IFCPTR_RETURN(pLength);
            *pLength = 0;

            ctl::ComPtr<mut::ITextRange> spRange;
            IFC_RETURN(pDocument->GetRange(0, 0, &spRange));

            INT32 storyLength = 0;
            IFC_RETURN(spRange->get_StoryLength(&storyLength));

            // RichEdit maintains a trailing implicit end-of-paragraph character ('\r').
            *pLength = storyLength > 1 ? (storyLength - 1) : 0;
            return S_OK;
        }

        _Check_return_ HRESULT ExtractBlocksFromDocument(
            _In_ mut::ITextDocument* pDocument,
            _In_ INT32 startPosition,
            _In_ INT32 endPosition,
            _Outptr_ wfc::IVector<xaml_docs::Block*>** ppBlocks)
        {
            IFCPTR_RETURN(pDocument);
            IFCPTR_RETURN(ppBlocks);
            *ppBlocks = nullptr;

            if (startPosition < 0 || endPosition < startPosition)
            {
                return E_INVALIDARG;
            }

            INT32 docLength = 0;
            IFC_RETURN(GetDocumentLength(pDocument, &docLength));

            const INT32 clampedStart = std::min(startPosition, docLength);
            const INT32 clampedEnd = std::min(endPosition, docLength);

            ctl::ComPtr<TrackerCollection<xaml_docs::Block*>> spBlocks;
            IFC_RETURN(ctl::make<TrackerCollection<xaml_docs::Block*>>(&spBlocks));

            if (clampedStart >= clampedEnd)
            {
                IFC_RETURN(spBlocks.CopyTo(ppBlocks));
                return S_OK;
            }

            wu::Color defaultForeground{};
            bool hasDefaultForeground = false;
            ctl::ComPtr<mut::ITextCharacterFormat> spDefaultCharFormat;
            if (SUCCEEDED(pDocument->GetDefaultCharacterFormat(&spDefaultCharFormat)) && spDefaultCharFormat)
            {
                if (SUCCEEDED(spDefaultCharFormat->get_ForegroundColor(&defaultForeground)) && defaultForeground.A > 0)
                {
                    hasDefaultForeground = true;
                }
            }

            ctl::ComPtr<IActivationFactory> spActivationFactory;
            spActivationFactory.Attach(ctl::ActivationFactoryCreator<DirectUI::FontFamilyFactory>::CreateActivationFactory());
            ctl::ComPtr<xaml_media::IFontFamilyFactory> spFontFamilyFactory;
            IFC_RETURN(spActivationFactory.As(&spFontFamilyFactory));

            ctl::ComPtr<DirectUI::Paragraph> spCurrentParagraph;
            ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spCurrentInlines;
            bool lastEndedWithParagraphBreak = false;

            INT32 pos = clampedStart;
            while (pos < clampedEnd)
            {
                ctl::ComPtr<mut::ITextRange> spRunRange;
                IFC_RETURN(pDocument->GetRange(pos, pos, &spRunRange));

                INT32 expanded = 0;
                IGNOREHR(spRunRange->Expand(mut::TextRangeUnit_CharacterFormat, &expanded));

                INT32 runEnd = pos + 1;
                IFC_RETURN(spRunRange->get_EndPosition(&runEnd));
                if (runEnd <= pos)
                {
                    runEnd = pos + 1;
                }
                if (runEnd > clampedEnd)
                {
                    runEnd = clampedEnd;
                }

                IFC_RETURN(spRunRange->SetRange(pos, runEnd));

                ctl::ComPtr<mut::ITextCharacterFormat> spCharFormat;
                IFC_RETURN(spRunRange->get_CharacterFormat(&spCharFormat));

                // Skip hidden runs (such as RichEdit's internal HYPERLINK field codes).
                mut::FormatEffect hiddenEffect = mut::FormatEffect_Off;
                if (SUCCEEDED(spCharFormat->get_Hidden(&hiddenEffect)) &&
                    hiddenEffect == mut::FormatEffect_On)
                {
                    pos = runEnd;
                    continue;
                }

                wrl_wrappers::HString runText;
                IFC_RETURN(spRunRange->GetText(mut::TextGetOptions_NoHidden, runText.ReleaseAndGetAddressOf()));

                wrl_wrappers::HString linkText;
                IGNOREHR(spRunRange->get_Link(linkText.ReleaseAndGetAddressOf()));

                UINT32 textLen = 0;
                const WCHAR* rawText = WindowsGetStringRawBuffer(runText.Get(), &textLen);

                if (textLen == 0)
                {
                    pos = runEnd;
                    continue;
                }

                // Consume all paragraphs within this formatting run in a single O(N) pass.
                UINT32 segmentStart = 0;
                for (UINT32 i = 0; i < textLen; ++i)
                {
                    const WCHAR ch = rawText[i];
                    if (ch == L'\r' || ch == L'\n')
                    {
                        if (!spCurrentParagraph)
                        {
                            const INT32 paraPos = std::min(pos + static_cast<INT32>(segmentStart), clampedEnd);
                            IFC_RETURN(CreateParagraphForPosition(pDocument, paraPos, &spCurrentParagraph, &spCurrentInlines));
                        }

                        IFC_RETURN(AppendFormattedSegment(
                            rawText + segmentStart,
                            i - segmentStart,
                            spCharFormat.Get(),
                            hasDefaultForeground,
                            defaultForeground,
                            linkText.Get(),
                            spFontFamilyFactory.Get(),
                            spCurrentInlines.Get()));

                        IFC_RETURN(spBlocks->Append(spCurrentParagraph.Get()));
                        spCurrentParagraph.Reset();
                        spCurrentInlines.Reset();
                        lastEndedWithParagraphBreak = true;

                        if (ch == L'\r' && (i + 1) < textLen && rawText[i + 1] == L'\n')
                        {
                            ++i;
                        }
                        segmentStart = i + 1;
                    }
                    else if (ch == L'\v')
                    {
                        if (!spCurrentParagraph)
                        {
                            const INT32 paraPos = std::min(pos + static_cast<INT32>(segmentStart), clampedEnd);
                            IFC_RETURN(CreateParagraphForPosition(pDocument, paraPos, &spCurrentParagraph, &spCurrentInlines));
                        }

                        IFC_RETURN(AppendFormattedSegment(
                            rawText + segmentStart,
                            i - segmentStart,
                            spCharFormat.Get(),
                            hasDefaultForeground,
                            defaultForeground,
                            linkText.Get(),
                            spFontFamilyFactory.Get(),
                            spCurrentInlines.Get()));

                        ctl::ComPtr<DirectUI::LineBreak> spLineBreak;
                        IFC_RETURN(ctl::make<DirectUI::LineBreak>(&spLineBreak));
                        IFC_RETURN(spCurrentInlines->Append(spLineBreak.Get()));

                        lastEndedWithParagraphBreak = false;
                        segmentStart = i + 1;
                    }
                }

                if (segmentStart < textLen)
                {
                    if (!spCurrentParagraph)
                    {
                        const INT32 paraPos = std::min(pos + static_cast<INT32>(segmentStart), clampedEnd);
                        IFC_RETURN(CreateParagraphForPosition(pDocument, paraPos, &spCurrentParagraph, &spCurrentInlines));
                    }

                    IFC_RETURN(AppendFormattedSegment(
                        rawText + segmentStart,
                        textLen - segmentStart,
                        spCharFormat.Get(),
                        hasDefaultForeground,
                        defaultForeground,
                        linkText.Get(),
                        spFontFamilyFactory.Get(),
                        spCurrentInlines.Get()));

                    lastEndedWithParagraphBreak = false;
                }

                pos = runEnd;
            }

            if (spCurrentParagraph)
            {
                IFC_RETURN(spBlocks->Append(spCurrentParagraph.Get()));
            }
            else if (lastEndedWithParagraphBreak)
            {
                // Preserve an explicit trailing paragraph break (e.g., trailing empty paragraph
                // or a sub-range ending with '\r') without adding RichEdit's implicit final EOP.
                ctl::ComPtr<DirectUI::Paragraph> spTrailingEmpty;
                ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spUnusedInlines;
                IFC_RETURN(CreateParagraphForPosition(pDocument, clampedEnd, &spTrailingEmpty, &spUnusedInlines));
                IFC_RETURN(spBlocks->Append(spTrailingEmpty.Get()));
            }

            IFC_RETURN(spBlocks.CopyTo(ppBlocks));
            return S_OK;
        }

        _Check_return_ HRESULT ReplaceRangeWithBlocksInDocument(
            _In_ mut::ITextDocument* pDocument,
            _In_ INT32 startPosition,
            _In_ INT32 endPosition,
            _In_ wfc::IIterable<xaml_docs::Block*>* pBlocks,
            _In_opt_ RichTextBlock* pSourceRoot)
        {
            IFCPTR_RETURN(pDocument);
            IFCPTR_RETURN(pBlocks);

            if (startPosition < 0 || endPosition < startPosition)
            {
                return E_INVALIDARG;
            }

            // Materialize the source sequence BEFORE mutating the target document so lazy
            // iterables backed by the same document are read before any edits occur.
            std::vector<ctl::ComPtr<xaml_docs::IBlock>> materializedBlocks;
            {
                ctl::ComPtr<wfc::IIterator<xaml_docs::Block*>> spIterator;
                IFC_RETURN(pBlocks->First(&spIterator));

                BOOLEAN hasCurrent = FALSE;
                IFC_RETURN(spIterator->get_HasCurrent(&hasCurrent));
                while (hasCurrent)
                {
                    ctl::ComPtr<xaml_docs::IBlock> spBlock;
                    IFC_RETURN(spIterator->get_Current(&spBlock));
                    if (spBlock)
                    {
                        materializedBlocks.push_back(std::move(spBlock));
                    }
                    IFC_RETURN(spIterator->MoveNext(&hasCurrent));
                }
            }

            INT32 docLength = 0;
            IFC_RETURN(GetDocumentLength(pDocument, &docLength));

            const INT32 clampedStart = std::min(startPosition, docLength);
            const INT32 clampedEnd = std::min(endPosition, docLength);

            const bool startsAtParaBoundary = (clampedStart == 0) || IsCharParagraphBreak(pDocument, clampedStart - 1);
            const bool endsAtParaBoundary = (clampedEnd >= docLength) || IsCharParagraphBreak(pDocument, clampedEnd);
            const bool resetFirstParagraph = startsAtParaBoundary && (endsAtParaBoundary || materializedBlocks.size() > 1);

            InheritedCharacterFormat rootFormat;
            if (pSourceRoot)
            {
                IFC_RETURN(SeedFormatFromRichTextBlock(pSourceRoot, &rootFormat));
            }

            ScopedUndoGroup undoGroup(pDocument);

            // Use a live ITextRange cursor across clearing and insertions so synchronous
            // TextChanging handlers cannot desynchronize offsets.
            ctl::ComPtr<mut::ITextRange> spCursorRange;
            IFC_RETURN(pDocument->GetRange(clampedStart, clampedEnd, &spCursorRange));
            if (clampedEnd > clampedStart)
            {
                wrl_wrappers::HStringReference emptyStr(L"");
                IFC_RETURN(spCursorRange->SetText(mut::TextSetOptions_None, emptyStr.Get()));
                IFC_RETURN(AdvanceCursorToRangeEnd(spCursorRange.Get(), spCursorRange.Get()));
            }

            bool isFirstBlock = true;
            for (const auto& spBlock : materializedBlocks)
            {
                if (!isFirstBlock)
                {
                    ctl::ComPtr<mut::ITextRange> spBreakRange;
                    IFC_RETURN(spCursorRange->GetClone(&spBreakRange));
                    wrl_wrappers::HStringReference paraBreak(L"\r");
                    IFC_RETURN(spBreakRange->SetText(mut::TextSetOptions_None, paraBreak.Get()));
                    IFC_RETURN(AdvanceCursorToRangeEnd(spBreakRange.Get(), spCursorRange.Get()));
                }

                ctl::ComPtr<mut::ITextRange> spParaAnchor;
                IFC_RETURN(spCursorRange->GetClone(&spParaAnchor));
                IGNOREHR(spParaAnchor->put_Gravity(mut::RangeGravity_Backward));

                InheritedCharacterFormat blockFormat;
                IFC_RETURN(rootFormat.Clone(&blockFormat));

                ctl::ComPtr<xaml_docs::ITextElement> spBlockTextElement;
                if (SUCCEEDED(spBlock.As(&spBlockTextElement)) && spBlockTextElement)
                {
                    IFC_RETURN(MergeTextElementFormat(spBlockTextElement.Get(), &blockFormat));
                }

                ctl::ComPtr<xaml_docs::IParagraph> spParagraph;
                if (SUCCEEDED(spBlock.As(&spParagraph)) && spParagraph)
                {
                    ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spInlines;
                    IFC_RETURN(spParagraph->get_Inlines(&spInlines));
                    if (spInlines)
                    {
                        IFC_RETURN(WriteInlinesToDocument(spInlines.Get(), blockFormat, pDocument, spCursorRange.Get()));
                    }
                }

                INT32 paraStart = 0;
                INT32 paraEnd = 0;
                IFC_RETURN(spParaAnchor->get_StartPosition(&paraStart));
                IFC_RETURN(spCursorRange->get_EndPosition(&paraEnd));
                if (paraStart > paraEnd)
                {
                    paraStart = paraEnd;
                }

                ctl::ComPtr<mut::ITextRange> spParaRange;
                IFC_RETURN(pDocument->GetRange(paraStart, paraEnd, &spParaRange));
                IFC_RETURN(ApplyBlockParagraphFormatToRange(
                    pDocument,
                    spBlock.Get(),
                    spParagraph.Get(),
                    pSourceRoot,
                    spParaRange.Get(),
                    !isFirstBlock || resetFirstParagraph));

                isFirstBlock = false;
            }

            return S_OK;
        }

        _Check_return_ HRESULT PopulateBlocksFromDocument(
            _In_ mut::ITextDocument* pDocument,
            _In_ wfc::IVector<xaml_docs::Block*>* pTargetBlocks)
        {
            IFCPTR_RETURN(pDocument);
            IFCPTR_RETURN(pTargetBlocks);

            INT32 docLength = 0;
            IFC_RETURN(GetDocumentLength(pDocument, &docLength));

            ctl::ComPtr<wfc::IVector<xaml_docs::Block*>> spExtracted;
            IFC_RETURN(ExtractBlocksFromDocument(pDocument, 0, docLength, &spExtracted));

            IFC_RETURN(pTargetBlocks->Clear());

            UINT32 count = 0;
            IFC_RETURN(spExtracted->get_Size(&count));
            for (UINT32 i = 0; i < count; ++i)
            {
                ctl::ComPtr<xaml_docs::IBlock> spBlock;
                IFC_RETURN(spExtracted->GetAt(i, &spBlock));
                if (spBlock)
                {
                    IFC_RETURN(pTargetBlocks->Append(spBlock.Get()));
                }
            }

            return S_OK;
        }

        _Check_return_ HRESULT CopyBlocksToDocument(
            _In_opt_ RichTextBlock* pSourceRoot,
            _In_ wfc::IIterable<xaml_docs::Block*>* pBlocks,
            _In_ mut::ITextDocument* pDocument)
        {
            IFCPTR_RETURN(pBlocks);
            IFCPTR_RETURN(pDocument);

            // ReplaceRangeWithBlocksInDocument materializes pBlocks before resolving bounds,
            // so pass INT_MAX as endPosition to cover the entire target document after materialization.
            IFC_RETURN(ReplaceRangeWithBlocksInDocument(pDocument, 0, INT_MAX, pBlocks, pSourceRoot));
            return S_OK;
        }
    }
}
