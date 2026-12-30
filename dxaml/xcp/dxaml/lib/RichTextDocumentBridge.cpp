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
    constexpr float c_fontSizeEpsilonPts = 0.05f;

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

    struct DocumentDefaults
    {
        bool hasForeground{ false };
        wu::Color foreground{};
        bool hasFontSize{ false };
        float fontSizePts{ 0.0f };
        float fontScale{ 1.0f };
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
            return S_OK;
        }
    };

    struct ActiveHyperlinkState
    {
        ctl::ComPtr<DirectUI::Hyperlink> hyperlink;
        ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> inlines;
        INT32 start{ -1 };
        INT32 end{ -1 };

        void Reset()
        {
            hyperlink.Reset();
            inlines.Reset();
            start = -1;
            end = -1;
        }
    };

    bool IsValidFloatValue(float value) { return value > c_undefinedFloatThreshold; }

    bool ColorsEqual(const wu::Color& a, const wu::Color& b)
    {
        return a.A == b.A && a.R == b.R && a.G == b.G && a.B == b.B;
    }

    float GetEffectiveFontScale()
    {
        if (auto* pCore = DXamlCore::GetCurrent())
        {
            if (auto* pHandle = pCore->GetHandle())
            {
                const float scale = pHandle->GetFontScale();
                if (scale > 0.0f)
                {
                    return scale;
                }
            }
        }
        return 1.0f;
    }

    DocumentDefaults QueryDocumentDefaults(_In_ mut::ITextDocument* pDocument)
    {
        DocumentDefaults defaults;
        defaults.fontScale = GetEffectiveFontScale();
        ctl::ComPtr<mut::ITextCharacterFormat> spDefault;
        if (SUCCEEDED(pDocument->GetDefaultCharacterFormat(&spDefault)) && spDefault)
        {
            wu::Color fg{};
            if (SUCCEEDED(spDefault->get_ForegroundColor(&fg)) && fg.A > 0)
            {
                defaults.hasForeground = true;
                defaults.foreground = fg;
            }
            FLOAT sizePts = 0.0f;
            if (SUCCEEDED(spDefault->get_Size(&sizePts)) && sizePts > 0.0f)
            {
                defaults.hasFontSize = true;
                defaults.fontSizePts = sizePts;
            }
        }
        return defaults;
    }

    // RichEdit models paragraph alignment visually (independent of FlowDirection), whereas
    // XAML TextAlignment Left/Right are logical start/end and swap under RightToLeft.
    xaml::TextAlignment MapParagraphAlignmentToTextAlignment(mut::ParagraphAlignment alignment, bool isRtl)
    {
        switch (alignment)
        {
            case mut::ParagraphAlignment_Center: return xaml::TextAlignment_Center;
            case mut::ParagraphAlignment_Justify: return xaml::TextAlignment_Justify;
            case mut::ParagraphAlignment_Left: return isRtl ? xaml::TextAlignment_Right : xaml::TextAlignment_Left;
            case mut::ParagraphAlignment_Right: return isRtl ? xaml::TextAlignment_Left : xaml::TextAlignment_Right;
            default: return xaml::TextAlignment_DetectFromContent;
        }
    }

    mut::ParagraphAlignment MapTextAlignmentToParagraphAlignment(xaml::TextAlignment alignment, bool isRtl)
    {
        switch (alignment)
        {
            case xaml::TextAlignment_Center: return mut::ParagraphAlignment_Center;
            case xaml::TextAlignment_Justify: return mut::ParagraphAlignment_Justify;
            case xaml::TextAlignment_Left: return isRtl ? mut::ParagraphAlignment_Right : mut::ParagraphAlignment_Left;
            case xaml::TextAlignment_Right: return isRtl ? mut::ParagraphAlignment_Left : mut::ParagraphAlignment_Right;
            default: return mut::ParagraphAlignment_Undefined;
        }
    }

    _Check_return_ HRESULT ApplyCharacterFormatToTextElement(
        _In_ mut::ITextCharacterFormat* pCharFormat,
        _In_ const DocumentDefaults& defaults,
        _In_ xaml_media::IFontFamilyFactory* pFontFamilyFactory,
        _In_ xaml_docs::ITextElement* pTextElement)
    {
        wrl_wrappers::HString fontName;
        if (SUCCEEDED(pCharFormat->get_Name(fontName.ReleaseAndGetAddressOf())) &&
            fontName.Get() != nullptr &&
            WindowsGetStringLen(fontName.Get()) > 0)
        {
            ctl::ComPtr<xaml_media::IFontFamily> spFontFamily;
            if (SUCCEEDED(pFontFamilyFactory->CreateInstanceWithName(fontName.Get(), nullptr, nullptr, &spFontFamily)) && spFontFamily)
            {
                IFC_RETURN(pTextElement->put_FontFamily(spFontFamily.Get()));
            }
        }

        // Skip stamping default-derived sizes so system text scaling is not baked and double-scaled.
        // Convert explicit sizes back to logical DIPs by dividing out the system font scale.
        FLOAT fontSizePoints = 0.0f;
        if (SUCCEEDED(pCharFormat->get_Size(&fontSizePoints)) &&
            fontSizePoints > 0.0f &&
            !(defaults.hasFontSize && std::abs(fontSizePoints - defaults.fontSizePts) < c_fontSizeEpsilonPts))
        {
            const double logicalDips = (static_cast<DOUBLE>(fontSizePoints) * c_dipsPerPoint) / static_cast<DOUBLE>(defaults.fontScale);
            IFC_RETURN(pTextElement->put_FontSize(logicalDips));
        }

        INT32 weight = 0;
        mut::FormatEffect boldEffect = mut::FormatEffect_Undefined;
        if (SUCCEEDED(pCharFormat->get_Weight(&weight)) && weight > 0 && weight <= 999)
        {
            wut::FontWeight fw{};
            fw.Weight = static_cast<UINT16>(weight);
            IFC_RETURN(pTextElement->put_FontWeight(fw));
        }
        else if (SUCCEEDED(pCharFormat->get_Bold(&boldEffect)) &&
            (boldEffect == mut::FormatEffect_On || boldEffect == mut::FormatEffect_Off))
        {
            wut::FontWeight fw{ boldEffect == mut::FormatEffect_On ? static_cast<UINT16>(700) : static_cast<UINT16>(400) };
            IFC_RETURN(pTextElement->put_FontWeight(fw));
        }

        // Check explicit FontStyle_Oblique before Italic so Oblique is not collapsed to Italic.
        wut::FontStyle fontStyle = wut::FontStyle_Normal;
        const bool hasFontStyle = SUCCEEDED(pCharFormat->get_FontStyle(&fontStyle)) &&
            (fontStyle == wut::FontStyle_Normal || fontStyle == wut::FontStyle_Italic || fontStyle == wut::FontStyle_Oblique);
        mut::FormatEffect italicEffect = mut::FormatEffect_Undefined;
        const bool hasItalic = SUCCEEDED(pCharFormat->get_Italic(&italicEffect)) &&
            (italicEffect == mut::FormatEffect_On || italicEffect == mut::FormatEffect_Off);
        if (hasFontStyle && fontStyle == wut::FontStyle_Oblique)
        {
            IFC_RETURN(pTextElement->put_FontStyle(wut::FontStyle_Oblique));
        }
        else if (hasItalic && italicEffect == mut::FormatEffect_On)
        {
            IFC_RETURN(pTextElement->put_FontStyle(wut::FontStyle_Italic));
        }
        else if (hasFontStyle)
        {
            IFC_RETURN(pTextElement->put_FontStyle(fontStyle));
        }
        else if (hasItalic)
        {
            IFC_RETURN(pTextElement->put_FontStyle(wut::FontStyle_Normal));
        }

        wut::FontStretch fontStretch = wut::FontStretch_Undefined;
        if (SUCCEEDED(pCharFormat->get_FontStretch(&fontStretch)) &&
            fontStretch >= wut::FontStretch_UltraCondensed &&
            fontStretch <= wut::FontStretch_UltraExpanded)
        {
            IFC_RETURN(pTextElement->put_FontStretch(fontStretch));
        }

        wut::TextDecorations decorations = wut::TextDecorations_None;
        bool hasDecorationInfo = false;
        mut::UnderlineType underline = mut::UnderlineType_Undefined;
        if (SUCCEEDED(pCharFormat->get_Underline(&underline)) && underline != mut::UnderlineType_Undefined)
        {
            hasDecorationInfo = true;
            if (underline != mut::UnderlineType_None) { decorations |= wut::TextDecorations_Underline; }
        }
        mut::FormatEffect strikethrough = mut::FormatEffect_Undefined;
        if (SUCCEEDED(pCharFormat->get_Strikethrough(&strikethrough)) &&
            (strikethrough == mut::FormatEffect_On || strikethrough == mut::FormatEffect_Off))
        {
            hasDecorationInfo = true;
            if (strikethrough == mut::FormatEffect_On) { decorations |= wut::TextDecorations_Strikethrough; }
        }
        if (hasDecorationInfo)
        {
            IFC_RETURN(pTextElement->put_TextDecorations(decorations));
        }

        // Copy Foreground only when it differs from the document's default theme color.
        wu::Color foregroundColor{};
        if (SUCCEEDED(pCharFormat->get_ForegroundColor(&foregroundColor)) &&
            foregroundColor.A > 0 &&
            !(defaults.hasForeground && ColorsEqual(foregroundColor, defaults.foreground)))
        {
            ctl::ComPtr<SolidColorBrush> spBrush;
            IFC_RETURN(ctl::make<SolidColorBrush>(&spBrush));
            IFC_RETURN(spBrush->put_Color(foregroundColor));
            IFC_RETURN(pTextElement->put_Foreground(spBrush.Get()));
        }

        wrl_wrappers::HString languageTag;
        if (SUCCEEDED(pCharFormat->get_LanguageTag(languageTag.ReleaseAndGetAddressOf())) &&
            languageTag.Get() != nullptr &&
            WindowsGetStringLen(languageTag.Get()) > 0)
        {
            IFC_RETURN(pTextElement->put_Language(languageTag.Get()));
        }

        return S_OK;
    }

    _Check_return_ HRESULT ApplyParagraphFormatToParagraph(
        _In_ mut::ITextParagraphFormat* pParaFormat,
        _In_ bool isControlRtl,
        _In_ DirectUI::Paragraph* pParagraph)
    {
        mut::FormatEffect rtlEffect = mut::FormatEffect_Undefined;
        const bool isRtl = isControlRtl ||
            (SUCCEEDED(pParaFormat->get_RightToLeft(&rtlEffect)) && rtlEffect == mut::FormatEffect_On);

        mut::ParagraphAlignment alignment = mut::ParagraphAlignment_Undefined;
        if (SUCCEEDED(pParaFormat->get_Alignment(&alignment)) &&
            alignment != mut::ParagraphAlignment_Undefined)
        {
            IFC_RETURN(pParagraph->put_TextAlignment(MapParagraphAlignmentToTextAlignment(alignment, isRtl)));
        }

        FLOAT firstLineIndent = 0.0f;
        if (SUCCEEDED(pParaFormat->get_FirstLineIndent(&firstLineIndent)) &&
            IsValidFloatValue(firstLineIndent) &&
            firstLineIndent != 0.0f)
        {
            IFC_RETURN(pParagraph->put_TextIndent(static_cast<DOUBLE>(firstLineIndent) * c_dipsPerPoint));
        }

        FLOAT leftIndent = 0.0f, rightIndent = 0.0f, spaceBefore = 0.0f, spaceAfter = 0.0f;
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
            IFC_RETURN(pParagraph->put_LineStackingStrategy(
                lineSpacingRule == mut::LineSpacingRule_Exactly
                    ? xaml::LineStackingStrategy_BlockLineHeight
                    : xaml::LineStackingStrategy_MaxHeight));
        }

        return S_OK;
    }

    _Check_return_ HRESULT CreateParagraphForPosition(
        _In_ mut::ITextDocument* pDocument,
        _In_ INT32 position,
        _In_ bool isControlRtl,
        _Outptr_ DirectUI::Paragraph** ppParagraph,
        _Outptr_ wfc::IVector<xaml_docs::Inline*>** ppInlines)
    {
        ctl::ComPtr<DirectUI::Paragraph> spParagraph;
        IFC_RETURN(ctl::make<DirectUI::Paragraph>(&spParagraph));

        ctl::ComPtr<mut::ITextRange> spParaRange;
        IFC_RETURN(pDocument->GetRange(position, position, &spParaRange));
        ctl::ComPtr<mut::ITextParagraphFormat> spParaFormat;
        IFC_RETURN(spParaRange->get_ParagraphFormat(&spParaFormat));
        IFC_RETURN(ApplyParagraphFormatToParagraph(spParaFormat.Get(), isControlRtl, spParagraph.Get()));

        IFC_RETURN(spParagraph->get_Inlines(ppInlines));
        *ppParagraph = spParagraph.Detach();
        return S_OK;
    }

    _Check_return_ HRESULT EnsureTargetInlineCollection(
        _In_ mut::ITextDocument* pDocument,
        _In_ INT32 runPos,
        _In_opt_ HSTRING linkText,
        _In_ wfc::IVector<xaml_docs::Inline*>* pParaInlines,
        _Inout_ ActiveHyperlinkState* pLinkState,
        _Outptr_ wfc::IVector<xaml_docs::Inline*>** ppTargetInlines)
    {
        *ppTargetInlines = nullptr;

        if (linkText == nullptr || WindowsGetStringLen(linkText) == 0)
        {
            pLinkState->Reset();
            *ppTargetInlines = pParaInlines;
            (*ppTargetInlines)->AddRef();
            return S_OK;
        }

        // Group adjacent mixed-format runs by the source link's own TOM range rather than URI.
        INT32 linkStart = runPos;
        INT32 linkEnd = runPos + 1;
        ctl::ComPtr<mut::ITextRange> spLinkProbe;
        if (SUCCEEDED(pDocument->GetRange(runPos, runPos, &spLinkProbe)) && spLinkProbe)
        {
            INT32 expanded = 0;
            if (SUCCEEDED(spLinkProbe->Expand(mut::TextRangeUnit_Link, &expanded)))
            {
                IGNOREHR(spLinkProbe->get_StartPosition(&linkStart));
                IGNOREHR(spLinkProbe->get_EndPosition(&linkEnd));
            }
        }

        if (pLinkState->inlines && pLinkState->start == linkStart && pLinkState->end == linkEnd)
        {
            return pLinkState->inlines.CopyTo(ppTargetInlines);
        }

        pLinkState->Reset();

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
                IFC_RETURN(pParaInlines->Append(spHyperlink.Get()));

                pLinkState->hyperlink = spHyperlink;
                pLinkState->inlines = spLinkInlines;
                pLinkState->start = linkStart;
                pLinkState->end = linkEnd;
                return spLinkInlines.CopyTo(ppTargetInlines);
            }
        }

        *ppTargetInlines = pParaInlines;
        (*ppTargetInlines)->AddRef();
        return S_OK;
    }

    _Check_return_ HRESULT AppendFormattedSegment(
        _In_ mut::ITextDocument* pDocument,
        _In_ INT32 runPos,
        _In_reads_(segmentLength) const WCHAR* pSegmentText,
        _In_ UINT32 segmentLength,
        _In_ mut::ITextCharacterFormat* pCharFormat,
        _In_ const DocumentDefaults& defaults,
        _In_opt_ HSTRING linkText,
        _In_ xaml_media::IFontFamilyFactory* pFontFamilyFactory,
        _In_ wfc::IVector<xaml_docs::Inline*>* pParaInlines,
        _Inout_ ActiveHyperlinkState* pLinkState)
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

        ctl::ComPtr<xaml_docs::ITextElement> spRunAsTextElement;
        IFC_RETURN(spRun.As(&spRunAsTextElement));
        IFC_RETURN(ApplyCharacterFormatToTextElement(pCharFormat, defaults, pFontFamilyFactory, spRunAsTextElement.Get()));

        ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spTargetInlines;
        IFC_RETURN(EnsureTargetInlineCollection(pDocument, runPos, linkText, pParaInlines, pLinkState, &spTargetInlines));
        IFC_RETURN(spTargetInlines->Append(spRun.Get()));
        return S_OK;
    }

    template <typename TElement>
    _Check_return_ HRESULT MergeTypographyProperties(
        _In_ TElement* pElement,
        _In_ CDependencyObject* pCoreDO,
        _In_ KnownPropertyIndex fontFamilyProp,
        _In_ KnownPropertyIndex fontSizeProp,
        _In_ KnownPropertyIndex fontWeightProp,
        _In_ KnownPropertyIndex fontStyleProp,
        _In_ KnownPropertyIndex fontStretchProp,
        _In_ KnownPropertyIndex textDecorationsProp,
        _In_ KnownPropertyIndex foregroundProp,
        _In_ KnownPropertyIndex languageProp,
        _Inout_ InheritedCharacterFormat* pFormat)
    {
        if (!pCoreDO->IsPropertyDefaultByIndex(fontFamilyProp))
        {
            ctl::ComPtr<xaml_media::IFontFamily> spFontFamily;
            IFC_RETURN(pElement->get_FontFamily(&spFontFamily));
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
        if (!pCoreDO->IsPropertyDefaultByIndex(fontSizeProp))
        {
            DOUBLE fontSize = 0.0;
            IFC_RETURN(pElement->get_FontSize(&fontSize));
            if (fontSize > 0.0) { pFormat->hasFontSize = true; pFormat->fontSize = fontSize; }
        }
        // Bold, Italic, and Underline constructors already set these properties,
        // so reading effective property values preserves both defaults and explicit resets.
        if (!pCoreDO->IsPropertyDefaultByIndex(fontWeightProp))
        {
            wut::FontWeight fontWeight{};
            IFC_RETURN(pElement->get_FontWeight(&fontWeight));
            if (fontWeight.Weight > 0) { pFormat->hasFontWeight = true; pFormat->fontWeight = fontWeight; }
        }
        if (!pCoreDO->IsPropertyDefaultByIndex(fontStyleProp))
        {
            wut::FontStyle fontStyle = wut::FontStyle_Normal;
            IFC_RETURN(pElement->get_FontStyle(&fontStyle));
            pFormat->hasFontStyle = true;
            pFormat->fontStyle = fontStyle;
        }
        if (!pCoreDO->IsPropertyDefaultByIndex(fontStretchProp))
        {
            wut::FontStretch fontStretch = wut::FontStretch_Normal;
            IFC_RETURN(pElement->get_FontStretch(&fontStretch));
            if (fontStretch >= wut::FontStretch_UltraCondensed && fontStretch <= wut::FontStretch_UltraExpanded)
            {
                pFormat->hasFontStretch = true;
                pFormat->fontStretch = fontStretch;
            }
        }
        if (!pCoreDO->IsPropertyDefaultByIndex(textDecorationsProp))
        {
            wut::TextDecorations decorations = wut::TextDecorations_None;
            IFC_RETURN(pElement->get_TextDecorations(&decorations));
            pFormat->hasTextDecorations = true;
            pFormat->textDecorations = decorations;
        }
        // Copy Foreground only if explicitly set (never bake a theme default color).
        if (!pCoreDO->IsPropertyDefaultByIndex(foregroundProp))
        {
            ctl::ComPtr<xaml_media::IBrush> spBrush;
            IFC_RETURN(pElement->get_Foreground(&spBrush));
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
        if (!pCoreDO->IsPropertyDefaultByIndex(languageProp))
        {
            wrl_wrappers::HString language;
            IFC_RETURN(pElement->get_Language(language.ReleaseAndGetAddressOf()));
            if (language.Get() != nullptr && WindowsGetStringLen(language.Get()) > 0)
            {
                pFormat->hasLanguage = true;
                IFC_RETURN(pFormat->language.Set(language.Get()));
            }
        }
        return S_OK;
    }

    _Check_return_ HRESULT SeedFormatFromRichTextBlock(
        _In_ RichTextBlock* pRichTextBlock,
        _Inout_ InheritedCharacterFormat* pFormat)
    {
        return MergeTypographyProperties(
            pRichTextBlock, pRichTextBlock->GetHandle(),
            KnownPropertyIndex::RichTextBlock_FontFamily, KnownPropertyIndex::RichTextBlock_FontSize,
            KnownPropertyIndex::RichTextBlock_FontWeight, KnownPropertyIndex::RichTextBlock_FontStyle,
            KnownPropertyIndex::RichTextBlock_FontStretch, KnownPropertyIndex::RichTextBlock_TextDecorations,
            KnownPropertyIndex::RichTextBlock_Foreground, KnownPropertyIndex::FrameworkElement_Language,
            pFormat);
    }

    _Check_return_ HRESULT MergeTextElementFormat(
        _In_ xaml_docs::ITextElement* pTextElement,
        _Inout_ InheritedCharacterFormat* pFormat)
    {
        ctl::ComPtr<DependencyObject> spDO;
        IFC_RETURN(ctl::do_query_interface(spDO, pTextElement));
        return MergeTypographyProperties(
            pTextElement, spDO->GetHandle(),
            KnownPropertyIndex::TextElement_FontFamily, KnownPropertyIndex::TextElement_FontSize,
            KnownPropertyIndex::TextElement_FontWeight, KnownPropertyIndex::TextElement_FontStyle,
            KnownPropertyIndex::TextElement_FontStretch, KnownPropertyIndex::TextElement_TextDecorations,
            KnownPropertyIndex::TextElement_Foreground, KnownPropertyIndex::TextElement_Language,
            pFormat);
    }

    _Check_return_ HRESULT ApplyInheritedFormatToRange(
        _In_ mut::ITextDocument* pDocument,
        _In_ const InheritedCharacterFormat& format,
        _In_ float fontScale,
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
            IFC_RETURN(spCharFormat->put_Size(static_cast<FLOAT>(format.fontSize * static_cast<DOUBLE>(fontScale) * c_pointsPerDip)));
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
            if (format.fontStyle != wut::FontStyle_Oblique)
            {
                IFC_RETURN(spCharFormat->put_Italic(
                    format.fontStyle == wut::FontStyle_Italic ? mut::FormatEffect_On : mut::FormatEffect_Off));
            }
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
        _In_ float fontScale,
        _In_ mut::ITextDocument* pDocument,
        _In_ mut::ITextRange* pCursorRange)
    {
        UINT32 count = 0;
        IFC_RETURN(pInlines->get_Size(&count));

        for (UINT32 i = 0; i < count; ++i)
        {
            ctl::ComPtr<xaml_docs::IInline> spInline;
            IFC_RETURN(pInlines->GetAt(i, &spInline));
            if (!spInline) { continue; }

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

                    ctl::ComPtr<mut::ITextRange> spRunRange;
                    IFC_RETURN(pCursorRange->GetClone(&spRunRange));
                    IFC_RETURN(spRunRange->SetText(mut::TextSetOptions_None, runText.Get()));
                    IFC_RETURN(ApplyInheritedFormatToRange(pDocument, runFormat, fontScale, spRunRange.Get()));
                    IFC_RETURN(AdvanceCursorToRangeEnd(spRunRange.Get(), pCursorRange));
                }
                continue;
            }

            ctl::ComPtr<xaml_docs::ILineBreak> spLineBreak;
            if (SUCCEEDED(spInline.As(&spLineBreak)) && spLineBreak)
            {
                InheritedCharacterFormat breakFormat;
                IFC_RETURN(parentFormat.Clone(&breakFormat));
                ctl::ComPtr<xaml_docs::ITextElement> spTextElement;
                IFC_RETURN(spInline.As(&spTextElement));
                IFC_RETURN(MergeTextElementFormat(spTextElement.Get(), &breakFormat));

                ctl::ComPtr<mut::ITextRange> spBreakRange;
                IFC_RETURN(pCursorRange->GetClone(&spBreakRange));
                wrl_wrappers::HStringReference softBreak(L"\v");
                IFC_RETURN(spBreakRange->SetText(mut::TextSetOptions_None, softBreak.Get()));
                IFC_RETURN(ApplyInheritedFormatToRange(pDocument, breakFormat, fontScale, spBreakRange.Get()));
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

                // If this Span is a Hyperlink, anchor its start and apply put_Link once over all child runs.
                wrl_wrappers::HString linkUri;
                ctl::ComPtr<mut::ITextRange> spLinkAnchor;
                ctl::ComPtr<xaml_docs::IHyperlink> spHyperlink;
                if (SUCCEEDED(spInline.As(&spHyperlink)) && spHyperlink)
                {
                    ctl::ComPtr<wf::IUriRuntimeClass> spUri;
                    if (SUCCEEDED(spHyperlink->get_NavigateUri(&spUri)) && spUri)
                    {
                        IGNOREHR(spUri->get_AbsoluteUri(linkUri.ReleaseAndGetAddressOf()));
                    }
                    if (linkUri.Get() != nullptr && WindowsGetStringLen(linkUri.Get()) > 0)
                    {
                        IFC_RETURN(pCursorRange->GetClone(&spLinkAnchor));
                        IGNOREHR(spLinkAnchor->put_Gravity(mut::RangeGravity_Backward));
                    }
                }

                ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spChildInlines;
                IFC_RETURN(spSpan->get_Inlines(&spChildInlines));
                if (spChildInlines)
                {
                    IFC_RETURN(WriteInlinesToDocument(spChildInlines.Get(), spanFormat, fontScale, pDocument, pCursorRange));
                }

                if (spLinkAnchor)
                {
                    INT32 linkStart = 0, linkEnd = 0;
                    IFC_RETURN(spLinkAnchor->get_StartPosition(&linkStart));
                    IFC_RETURN(pCursorRange->get_EndPosition(&linkEnd));
                    if (linkEnd > linkStart)
                    {
                        UINT32 uriLen = 0;
                        const WCHAR* uriRaw = WindowsGetStringRawBuffer(linkUri.Get(), &uriLen);
                        std::wstring quotedUri;
                        quotedUri.reserve(uriLen + 2);
                        quotedUri.push_back(L'"');
                        quotedUri.append(uriRaw, uriLen);
                        quotedUri.push_back(L'"');

                        wrl_wrappers::HString quotedHString;
                        IFC_RETURN(quotedHString.Set(quotedUri.c_str(), static_cast<UINT32>(quotedUri.size())));

                        ctl::ComPtr<mut::ITextRange> spLinkRange;
                        IFC_RETURN(pDocument->GetRange(linkStart, linkEnd, &spLinkRange));
                        IGNOREHR(spLinkRange->put_Link(quotedHString.Get()));
                        IFC_RETURN(AdvanceCursorToRangeEnd(spLinkRange.Get(), pCursorRange));
                    }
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
        _In_ bool isRtl,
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
            const auto mapped = MapTextAlignmentToParagraphAlignment(alignment, isRtl);
            if (mapped != mut::ParagraphAlignment_Undefined) { IFC_RETURN(spParaFormat->put_Alignment(mapped)); }
        }
        else if (pSourceRoot && !pSourceRoot->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::RichTextBlock_TextAlignment))
        {
            xaml::TextAlignment alignment = xaml::TextAlignment_DetectFromContent;
            IFC_RETURN(pSourceRoot->get_TextAlignment(&alignment));
            const auto mapped = MapTextAlignmentToParagraphAlignment(alignment, isRtl);
            if (mapped != mut::ParagraphAlignment_Undefined) { IFC_RETURN(spParaFormat->put_Alignment(mapped)); }
        }

        // Preserve unspecified indent components when modifying an existing paragraph (!resetToDefault).
        FLOAT firstLineIndentPts = 0.0f, leftIndentPts = 0.0f, rightIndentPts = 0.0f;
        if (!resetToDefault)
        {
            FLOAT existing = 0.0f;
            if (SUCCEEDED(spParaFormat->get_FirstLineIndent(&existing)) && IsValidFloatValue(existing)) { firstLineIndentPts = existing; }
            if (SUCCEEDED(spParaFormat->get_LeftIndent(&existing)) && IsValidFloatValue(existing)) { leftIndentPts = existing; }
            if (SUCCEEDED(spParaFormat->get_RightIndent(&existing)) && IsValidFloatValue(existing)) { rightIndentPts = existing; }
        }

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
            xaml::LineStackingStrategy strategy = xaml::LineStackingStrategy_MaxHeight;
            if (!pCoreDO->IsPropertyDefaultByIndex(KnownPropertyIndex::Block_LineStackingStrategy))
            {
                IFC_RETURN(pBlock->get_LineStackingStrategy(&strategy));
            }
            else if (pSourceRoot && !pSourceRoot->GetHandle()->IsPropertyDefaultByIndex(KnownPropertyIndex::RichTextBlock_LineStackingStrategy))
            {
                IFC_RETURN(pSourceRoot->get_LineStackingStrategy(&strategy));
            }

            const mut::LineSpacingRule rule = (strategy == xaml::LineStackingStrategy_MaxHeight)
                ? mut::LineSpacingRule_AtLeast
                : mut::LineSpacingRule_Exactly;
            IFC_RETURN(spParaFormat->SetLineSpacing(rule, static_cast<FLOAT>(lineHeight * c_pointsPerDip)));
        }

        return S_OK;
    }

    bool IsCharParagraphBreak(_In_ mut::ITextDocument* pDocument, _In_ INT32 charPos)
    {
        ctl::ComPtr<mut::ITextRange> spCharRange;
        if (FAILED(pDocument->GetRange(charPos, charPos + 1, &spCharRange)) || !spCharRange) { return false; }
        wrl_wrappers::HString chStr;
        if (FAILED(spCharRange->GetText(mut::TextGetOptions_None, chStr.ReleaseAndGetAddressOf()))) { return false; }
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
            _In_ xaml::FlowDirection flowDirection,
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

            const bool isControlRtl = (flowDirection == xaml::FlowDirection_RightToLeft);
            const DocumentDefaults defaults = QueryDocumentDefaults(pDocument);

            ctl::ComPtr<IActivationFactory> spActivationFactory;
            spActivationFactory.Attach(ctl::ActivationFactoryCreator<DirectUI::FontFamilyFactory>::CreateActivationFactory());
            ctl::ComPtr<xaml_media::IFontFamilyFactory> spFontFamilyFactory;
            IFC_RETURN(spActivationFactory.As(&spFontFamilyFactory));

            ctl::ComPtr<DirectUI::Paragraph> spCurrentParagraph;
            ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spCurrentInlines;
            ActiveHyperlinkState linkState;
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
                if (runEnd <= pos) { runEnd = pos + 1; }
                if (runEnd > clampedEnd) { runEnd = clampedEnd; }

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
                        const INT32 segPos = std::min(pos + static_cast<INT32>(segmentStart), clampedEnd);
                        if (!spCurrentParagraph)
                        {
                            IFC_RETURN(CreateParagraphForPosition(pDocument, segPos, isControlRtl, &spCurrentParagraph, &spCurrentInlines));
                            linkState.Reset();
                        }

                        if (i > segmentStart)
                        {
                            IFC_RETURN(AppendFormattedSegment(
                                pDocument, segPos, rawText + segmentStart, i - segmentStart,
                                spCharFormat.Get(), defaults, linkText.Get(),
                                spFontFamilyFactory.Get(), spCurrentInlines.Get(), &linkState));
                        }
                        else
                        {
                            // Preserve character formatting (e.g. FontSize) on blank paragraphs.
                            UINT32 inlineCount = 0;
                            IFC_RETURN(spCurrentInlines->get_Size(&inlineCount));
                            if (inlineCount == 0)
                            {
                                ctl::ComPtr<xaml_docs::ITextElement> spParaTE;
                                IFC_RETURN(spCurrentParagraph.As(&spParaTE));
                                IFC_RETURN(ApplyCharacterFormatToTextElement(
                                    spCharFormat.Get(), defaults, spFontFamilyFactory.Get(), spParaTE.Get()));
                            }
                        }

                        IFC_RETURN(spBlocks->Append(spCurrentParagraph.Get()));
                        spCurrentParagraph.Reset();
                        spCurrentInlines.Reset();
                        linkState.Reset();
                        lastEndedWithParagraphBreak = true;

                        if (ch == L'\r' && (i + 1) < textLen && rawText[i + 1] == L'\n') { ++i; }
                        segmentStart = i + 1;
                    }
                    else if (ch == L'\v')
                    {
                        const INT32 segPos = std::min(pos + static_cast<INT32>(segmentStart), clampedEnd);
                        if (!spCurrentParagraph)
                        {
                            IFC_RETURN(CreateParagraphForPosition(pDocument, segPos, isControlRtl, &spCurrentParagraph, &spCurrentInlines));
                            linkState.Reset();
                        }

                        if (i > segmentStart)
                        {
                            IFC_RETURN(AppendFormattedSegment(
                                pDocument, segPos, rawText + segmentStart, i - segmentStart,
                                spCharFormat.Get(), defaults, linkText.Get(),
                                spFontFamilyFactory.Get(), spCurrentInlines.Get(), &linkState));
                        }

                        ctl::ComPtr<DirectUI::LineBreak> spLineBreak;
                        IFC_RETURN(ctl::make<DirectUI::LineBreak>(&spLineBreak));
                        ctl::ComPtr<xaml_docs::ITextElement> spBreakTE;
                        IFC_RETURN(spLineBreak.As(&spBreakTE));
                        IFC_RETURN(ApplyCharacterFormatToTextElement(
                            spCharFormat.Get(), defaults, spFontFamilyFactory.Get(), spBreakTE.Get()));

                        ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spTargetInlines;
                        IFC_RETURN(EnsureTargetInlineCollection(
                            pDocument, std::min(pos + static_cast<INT32>(i), clampedEnd),
                            linkText.Get(), spCurrentInlines.Get(), &linkState, &spTargetInlines));
                        IFC_RETURN(spTargetInlines->Append(spLineBreak.Get()));

                        lastEndedWithParagraphBreak = false;
                        segmentStart = i + 1;
                    }
                }

                if (segmentStart < textLen)
                {
                    const INT32 segPos = std::min(pos + static_cast<INT32>(segmentStart), clampedEnd);
                    if (!spCurrentParagraph)
                    {
                        IFC_RETURN(CreateParagraphForPosition(pDocument, segPos, isControlRtl, &spCurrentParagraph, &spCurrentInlines));
                        linkState.Reset();
                    }

                    IFC_RETURN(AppendFormattedSegment(
                        pDocument, segPos, rawText + segmentStart, textLen - segmentStart,
                        spCharFormat.Get(), defaults, linkText.Get(),
                        spFontFamilyFactory.Get(), spCurrentInlines.Get(), &linkState));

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
                // Preserve an explicit trailing paragraph break and its character formatting.
                ctl::ComPtr<DirectUI::Paragraph> spTrailingEmpty;
                ctl::ComPtr<wfc::IVector<xaml_docs::Inline*>> spUnusedInlines;
                IFC_RETURN(CreateParagraphForPosition(pDocument, clampedEnd, isControlRtl, &spTrailingEmpty, &spUnusedInlines));

                ctl::ComPtr<mut::ITextRange> spTrailingRange;
                if (SUCCEEDED(pDocument->GetRange(clampedEnd, clampedEnd, &spTrailingRange)) && spTrailingRange)
                {
                    ctl::ComPtr<mut::ITextCharacterFormat> spTrailingCF;
                    if (SUCCEEDED(spTrailingRange->get_CharacterFormat(&spTrailingCF)) && spTrailingCF)
                    {
                        ctl::ComPtr<xaml_docs::ITextElement> spTrailingTE;
                        IFC_RETURN(spTrailingEmpty.As(&spTrailingTE));
                        IFC_RETURN(ApplyCharacterFormatToTextElement(
                            spTrailingCF.Get(), defaults, spFontFamilyFactory.Get(), spTrailingTE.Get()));
                    }
                }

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
            _In_ xaml::FlowDirection flowDirection,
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
                    if (spBlock) { materializedBlocks.push_back(std::move(spBlock)); }
                    IFC_RETURN(spIterator->MoveNext(&hasCurrent));
                }
            }

            INT32 docLength = 0;
            IFC_RETURN(GetDocumentLength(pDocument, &docLength));

            const INT32 clampedStart = std::min(startPosition, docLength);
            const INT32 clampedEnd = std::min(endPosition, docLength);

            const bool startsAtParaBoundary = (clampedStart == 0) || IsCharParagraphBreak(pDocument, clampedStart - 1);
            const bool endsAtParaBoundary = (clampedEnd >= docLength) || IsCharParagraphBreak(pDocument, clampedEnd);
            const bool isRtl = (flowDirection == xaml::FlowDirection_RightToLeft);
            const float fontScale = GetEffectiveFontScale();

            // When splitting an existing paragraph with 2+ blocks, save the trailing paragraph's
            // format before earlier interior blocks reset their paragraph formatting.
            ctl::ComPtr<mut::ITextParagraphFormat> spOriginalTailParaFormat;
            if (!endsAtParaBoundary && materializedBlocks.size() > 1)
            {
                ctl::ComPtr<mut::ITextRange> spTailRange;
                ctl::ComPtr<mut::ITextParagraphFormat> spTailPf;
                if (SUCCEEDED(pDocument->GetRange(clampedEnd, clampedEnd, &spTailRange)) &&
                    spTailRange &&
                    SUCCEEDED(spTailRange->get_ParagraphFormat(&spTailPf)) &&
                    spTailPf)
                {
                    IGNOREHR(spTailPf->GetClone(&spOriginalTailParaFormat));
                }
            }

            InheritedCharacterFormat rootFormat;
            if (pSourceRoot)
            {
                IFC_RETURN(SeedFormatFromRichTextBlock(pSourceRoot, &rootFormat));
            }

            ScopedUndoGroup undoGroup(pDocument);

            // Track a live ITextRange cursor across clearing and insertions so synchronous
            // TextChanging handlers cannot desynchronize offsets.
            ctl::ComPtr<mut::ITextRange> spCursorRange;
            IFC_RETURN(pDocument->GetRange(clampedStart, clampedEnd, &spCursorRange));
            if (clampedEnd > clampedStart)
            {
                wrl_wrappers::HStringReference emptyStr(L"");
                IFC_RETURN(spCursorRange->SetText(mut::TextSetOptions_None, emptyStr.Get()));
                IFC_RETURN(AdvanceCursorToRangeEnd(spCursorRange.Get(), spCursorRange.Get()));
            }

            const size_t blockCount = materializedBlocks.size();
            InheritedCharacterFormat prevBlockFormat;

            for (size_t blockIdx = 0; blockIdx < blockCount; ++blockIdx)
            {
                const auto& spBlock = materializedBlocks[blockIdx];
                const bool isFirst = (blockIdx == 0);
                const bool isLast = (blockIdx + 1 == blockCount);

                if (!isFirst)
                {
                    ctl::ComPtr<mut::ITextRange> spBreakRange;
                    IFC_RETURN(spCursorRange->GetClone(&spBreakRange));
                    wrl_wrappers::HStringReference paraBreak(L"\r");
                    IFC_RETURN(spBreakRange->SetText(mut::TextSetOptions_None, paraBreak.Get()));
                    IFC_RETURN(ApplyInheritedFormatToRange(pDocument, prevBlockFormat, fontScale, spBreakRange.Get()));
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
                        IFC_RETURN(WriteInlinesToDocument(spInlines.Get(), blockFormat, fontScale, pDocument, spCursorRange.Get()));
                    }
                }

                INT32 paraStart = 0, paraEnd = 0;
                IFC_RETURN(spParaAnchor->get_StartPosition(&paraStart));
                IFC_RETURN(spCursorRange->get_EndPosition(&paraEnd));
                if (paraStart > paraEnd) { paraStart = paraEnd; }

                // If the final block is empty (blank paragraph), apply its character formatting
                // to the trailing EOP so font size / line height survive round trips.
                if (isLast && paraStart == paraEnd)
                {
                    ctl::ComPtr<mut::ITextRange> spEopRange;
                    IFC_RETURN(pDocument->GetRange(paraEnd, paraEnd + 1, &spEopRange));
                    IGNOREHR(ApplyInheritedFormatToRange(pDocument, blockFormat, fontScale, spEopRange.Get()));
                }

                // Preserve existing paragraph format on the first/last block when merging into
                // an existing paragraph interior; reset strictly replaced/new paragraphs to defaults.
                const bool resetParagraph = (isFirst ? startsAtParaBoundary : true) && (isLast ? endsAtParaBoundary : true);

                ctl::ComPtr<mut::ITextRange> spParaRange;
                IFC_RETURN(pDocument->GetRange(paraStart, paraEnd, &spParaRange));
                if (isLast && spOriginalTailParaFormat)
                {
                    ctl::ComPtr<mut::ITextParagraphFormat> spLastPf;
                    if (SUCCEEDED(spParaRange->get_ParagraphFormat(&spLastPf)) && spLastPf)
                    {
                        IGNOREHR(spLastPf->SetClone(spOriginalTailParaFormat.Get()));
                    }
                }
                IFC_RETURN(ApplyBlockParagraphFormatToRange(
                    pDocument, spBlock.Get(), spParagraph.Get(), pSourceRoot,
                    isRtl, spParaRange.Get(), resetParagraph));

                IFC_RETURN(blockFormat.Clone(&prevBlockFormat));
            }

            return S_OK;
        }

        _Check_return_ HRESULT PopulateBlocksFromDocument(
            _In_ mut::ITextDocument* pDocument,
            _In_ xaml::FlowDirection flowDirection,
            _In_ wfc::IVector<xaml_docs::Block*>* pTargetBlocks)
        {
            IFCPTR_RETURN(pDocument);
            IFCPTR_RETURN(pTargetBlocks);

            INT32 docLength = 0;
            IFC_RETURN(GetDocumentLength(pDocument, &docLength));

            ctl::ComPtr<wfc::IVector<xaml_docs::Block*>> spExtracted;
            IFC_RETURN(ExtractBlocksFromDocument(pDocument, 0, docLength, flowDirection, &spExtracted));

            IFC_RETURN(pTargetBlocks->Clear());

            UINT32 count = 0;
            IFC_RETURN(spExtracted->get_Size(&count));
            for (UINT32 i = 0; i < count; ++i)
            {
                ctl::ComPtr<xaml_docs::IBlock> spBlock;
                IFC_RETURN(spExtracted->GetAt(i, &spBlock));
                if (spBlock) { IFC_RETURN(pTargetBlocks->Append(spBlock.Get())); }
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

            xaml::FlowDirection flowDirection = xaml::FlowDirection_LeftToRight;
            if (pSourceRoot)
            {
                IGNOREHR(pSourceRoot->get_FlowDirection(&flowDirection));
            }

            IFC_RETURN(ReplaceRangeWithBlocksInDocument(pDocument, 0, INT_MAX, pBlocks, flowDirection, pSourceRoot));
            return S_OK;
        }
    }
}
