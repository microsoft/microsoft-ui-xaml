// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <dwrite.h>
#include <atomic>
#include <vector>

// Memory optimization (opt-in via WINUI_ELEMENT_LAZY_TEXTLAYOUT=1).
//
// A retained IDWriteTextLayout costs ~18 KB even for a short string, and CTextBlock keeps one per laid-out
// TextBlock purely so it can answer metric queries and redraw later. The glyph runs needed for rendering are
// captured into the D2DTextDrawingContext during ArrangeOverride, so after arrange the real layout can be
// released and replaced with this lightweight stand-in.
//
// GetMetrics/GetLineMetrics are served from values captured from the real layout at release time. Any other
// call asks the owning CTextBlock to rebuild the real layout (same text, properties and max width/height)
// and is then forwarded to it.
class LazyDWriteTextLayout final : public IDWriteTextLayout
{
public:
    using MaterializeCallback = HRESULT (*)(void* owner);

    LazyDWriteTextLayout(
        _In_ void* owner,
        _In_ MaterializeCallback materialize,
        const DWRITE_TEXT_METRICS& metrics,
        std::vector<DWRITE_LINE_METRICS>&& lineMetrics,
        float maxWidth,
        float maxHeight) noexcept
        : m_owner(owner)
        , m_materialize(materialize)
        , m_metrics(metrics)
        , m_lineMetrics(std::move(lineMetrics))
        , m_maxWidth(maxWidth)
        , m_maxHeight(maxHeight)
    {
        s_liveCount.fetch_add(1, std::memory_order_relaxed);
    }

    float GetCapturedMaxWidth() const { return m_maxWidth; }
    float GetCapturedMaxHeight() const { return m_maxHeight; }

    // Called by the owner once it has rebuilt the real layout. From then on all calls are forwarded.
    void SetRealLayout(_In_ IDWriteTextLayout* real) noexcept
    {
        m_real = real;
        m_lineMetrics.clear();
        m_lineMetrics.shrink_to_fit();
        m_owner = nullptr;
    }

    // Called by the owner when it drops this object (or is destroyed).
    void DetachOwner() noexcept { m_owner = nullptr; }

    static uint64_t GetLiveCount() { return s_liveCount.load(std::memory_order_relaxed); }
    static uint64_t GetMaterializeCount() { return s_materializeCount.load(std::memory_order_relaxed); }
    static uint64_t GetCreatedCount() { return s_createdCount.load(std::memory_order_relaxed); }
    static void OnCreated() { s_createdCount.fetch_add(1, std::memory_order_relaxed); }

    // IUnknown
    STDMETHOD(QueryInterface)(REFIID riid, _COM_Outptr_ void** ppv) noexcept override
    {
        if (ppv == nullptr)
        {
            return E_POINTER;
        }
        *ppv = nullptr;
        if (riid == __uuidof(IUnknown) || riid == __uuidof(IDWriteTextFormat) || riid == __uuidof(IDWriteTextLayout))
        {
            *ppv = static_cast<IDWriteTextLayout*>(this);
            AddRef();
            return S_OK;
        }
        Microsoft::WRL::ComPtr<IDWriteTextLayout> real;
        HRESULT hr = EnsureReal(real);
        if (FAILED(hr))
        {
            return hr;
        }
        return real->QueryInterface(riid, ppv);
    }

    STDMETHOD_(ULONG, AddRef)() noexcept override
    {
        return static_cast<ULONG>(InterlockedIncrement(&m_refCount));
    }

    STDMETHOD_(ULONG, Release)() noexcept override
    {
        const ULONG count = static_cast<ULONG>(InterlockedDecrement(&m_refCount));
        if (count == 0)
        {
            delete this;
        }
        return count;
    }

    // Served from the captured values while the real layout is not materialized.
    STDMETHOD(GetMetrics)(_Out_ DWRITE_TEXT_METRICS* textMetrics) noexcept override
    {
        if (m_real)
        {
            return m_real->GetMetrics(textMetrics);
        }
        *textMetrics = m_metrics;
        return S_OK;
    }

    STDMETHOD(GetLineMetrics)(_Out_writes_opt_(maxLineCount) DWRITE_LINE_METRICS* lineMetrics, UINT32 maxLineCount, _Out_ UINT32* actualLineCount) noexcept override
    {
        if (m_real)
        {
            return m_real->GetLineMetrics(lineMetrics, maxLineCount, actualLineCount);
        }
        const UINT32 count = static_cast<UINT32>(m_lineMetrics.size());
        *actualLineCount = count;
        if (lineMetrics == nullptr || maxLineCount < count)
        {
            return E_NOT_SUFFICIENT_BUFFER;
        }
        std::copy(m_lineMetrics.begin(), m_lineMetrics.end(), lineMetrics);
        return S_OK;
    }

    // Everything else materializes the real layout and forwards.
    // ---- IDWriteTextFormat
    STDMETHOD(SetTextAlignment)(DWRITE_TEXT_ALIGNMENT textAlignment) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetTextAlignment(textAlignment); }
    STDMETHOD(SetParagraphAlignment)(DWRITE_PARAGRAPH_ALIGNMENT paragraphAlignment) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetParagraphAlignment(paragraphAlignment); }
    STDMETHOD(SetWordWrapping)(DWRITE_WORD_WRAPPING wordWrapping) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetWordWrapping(wordWrapping); }
    STDMETHOD(SetReadingDirection)(DWRITE_READING_DIRECTION readingDirection) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetReadingDirection(readingDirection); }
    STDMETHOD(SetFlowDirection)(DWRITE_FLOW_DIRECTION flowDirection) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetFlowDirection(flowDirection); }
    STDMETHOD(SetIncrementalTabStop)(FLOAT incrementalTabStop) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetIncrementalTabStop(incrementalTabStop); }
    STDMETHOD(SetTrimming)(_In_ DWRITE_TRIMMING const* trimmingOptions, _In_opt_ IDWriteInlineObject* trimmingSign) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetTrimming(trimmingOptions, trimmingSign); }
    STDMETHOD(SetLineSpacing)(DWRITE_LINE_SPACING_METHOD lineSpacingMethod, FLOAT lineSpacing, FLOAT baseline) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetLineSpacing(lineSpacingMethod, lineSpacing, baseline); }
    STDMETHOD_(DWRITE_TEXT_ALIGNMENT, GetTextAlignment)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetTextAlignment(); }
    STDMETHOD_(DWRITE_PARAGRAPH_ALIGNMENT, GetParagraphAlignment)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetParagraphAlignment(); }
    STDMETHOD_(DWRITE_WORD_WRAPPING, GetWordWrapping)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetWordWrapping(); }
    STDMETHOD_(DWRITE_READING_DIRECTION, GetReadingDirection)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetReadingDirection(); }
    STDMETHOD_(DWRITE_FLOW_DIRECTION, GetFlowDirection)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetFlowDirection(); }
    STDMETHOD_(FLOAT, GetIncrementalTabStop)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetIncrementalTabStop(); }
    STDMETHOD(GetTrimming)(_Out_ DWRITE_TRIMMING* trimmingOptions, _COM_Outptr_ IDWriteInlineObject** trimmingSign) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetTrimming(trimmingOptions, trimmingSign); }
    STDMETHOD(GetLineSpacing)(_Out_ DWRITE_LINE_SPACING_METHOD* lineSpacingMethod, _Out_ FLOAT* lineSpacing, _Out_ FLOAT* baseline) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetLineSpacing(lineSpacingMethod, lineSpacing, baseline); }
    STDMETHOD(GetFontCollection)(_COM_Outptr_ IDWriteFontCollection** fontCollection) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontCollection(fontCollection); }
    STDMETHOD_(UINT32, GetFontFamilyNameLength)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetFontFamilyNameLength(); }
    STDMETHOD(GetFontFamilyName)(_Out_writes_z_(nameSize) WCHAR* fontFamilyName, UINT32 nameSize) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontFamilyName(fontFamilyName, nameSize); }
    STDMETHOD_(DWRITE_FONT_WEIGHT, GetFontWeight)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetFontWeight(); }
    STDMETHOD_(DWRITE_FONT_STYLE, GetFontStyle)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetFontStyle(); }
    STDMETHOD_(DWRITE_FONT_STRETCH, GetFontStretch)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetFontStretch(); }
    STDMETHOD_(FLOAT, GetFontSize)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetFontSize(); }
    STDMETHOD_(UINT32, GetLocaleNameLength)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetLocaleNameLength(); }
    STDMETHOD(GetLocaleName)(_Out_writes_z_(nameSize) WCHAR* localeName, UINT32 nameSize) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetLocaleName(localeName, nameSize); }
    // ---- IDWriteTextLayout
    STDMETHOD(SetMaxWidth)(FLOAT maxWidth) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetMaxWidth(maxWidth); }
    STDMETHOD(SetMaxHeight)(FLOAT maxHeight) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetMaxHeight(maxHeight); }
    STDMETHOD(SetFontCollection)(_In_ IDWriteFontCollection* fontCollection, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetFontCollection(fontCollection, textRange); }
    STDMETHOD(SetFontFamilyName)(_In_z_ WCHAR const* fontFamilyName, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetFontFamilyName(fontFamilyName, textRange); }
    STDMETHOD(SetFontWeight)(DWRITE_FONT_WEIGHT fontWeight, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetFontWeight(fontWeight, textRange); }
    STDMETHOD(SetFontStyle)(DWRITE_FONT_STYLE fontStyle, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetFontStyle(fontStyle, textRange); }
    STDMETHOD(SetFontStretch)(DWRITE_FONT_STRETCH fontStretch, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetFontStretch(fontStretch, textRange); }
    STDMETHOD(SetFontSize)(FLOAT fontSize, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetFontSize(fontSize, textRange); }
    STDMETHOD(SetUnderline)(BOOL hasUnderline, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetUnderline(hasUnderline, textRange); }
    STDMETHOD(SetStrikethrough)(BOOL hasStrikethrough, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetStrikethrough(hasStrikethrough, textRange); }
    STDMETHOD(SetDrawingEffect)(IUnknown* drawingEffect, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetDrawingEffect(drawingEffect, textRange); }
    STDMETHOD(SetInlineObject)(_In_ IDWriteInlineObject* inlineObject, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetInlineObject(inlineObject, textRange); }
    STDMETHOD(SetTypography)(_In_ IDWriteTypography* typography, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetTypography(typography, textRange); }
    STDMETHOD(SetLocaleName)(_In_z_ WCHAR const* localeName, DWRITE_TEXT_RANGE textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->SetLocaleName(localeName, textRange); }
    STDMETHOD_(FLOAT, GetMaxWidth)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetMaxWidth(); }
    STDMETHOD_(FLOAT, GetMaxHeight)() noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return {}; } return real->GetMaxHeight(); }
    STDMETHOD(GetFontCollection)(UINT32 currentPosition, _COM_Outptr_ IDWriteFontCollection** fontCollection, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontCollection(currentPosition, fontCollection, textRange); }
    STDMETHOD(GetFontFamilyNameLength)(UINT32 currentPosition, _Out_ UINT32* nameLength, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontFamilyNameLength(currentPosition, nameLength, textRange); }
    STDMETHOD(GetFontFamilyName)(UINT32 currentPosition, _Out_writes_z_(nameSize) WCHAR* fontFamilyName, UINT32 nameSize, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontFamilyName(currentPosition, fontFamilyName, nameSize, textRange); }
    STDMETHOD(GetFontWeight)(UINT32 currentPosition, _Out_ DWRITE_FONT_WEIGHT* fontWeight, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontWeight(currentPosition, fontWeight, textRange); }
    STDMETHOD(GetFontStyle)(UINT32 currentPosition, _Out_ DWRITE_FONT_STYLE* fontStyle, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontStyle(currentPosition, fontStyle, textRange); }
    STDMETHOD(GetFontStretch)(UINT32 currentPosition, _Out_ DWRITE_FONT_STRETCH* fontStretch, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontStretch(currentPosition, fontStretch, textRange); }
    STDMETHOD(GetFontSize)(UINT32 currentPosition, _Out_ FLOAT* fontSize, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetFontSize(currentPosition, fontSize, textRange); }
    STDMETHOD(GetUnderline)(UINT32 currentPosition, _Out_ BOOL* hasUnderline, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetUnderline(currentPosition, hasUnderline, textRange); }
    STDMETHOD(GetStrikethrough)(UINT32 currentPosition, _Out_ BOOL* hasStrikethrough, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetStrikethrough(currentPosition, hasStrikethrough, textRange); }
    STDMETHOD(GetDrawingEffect)(UINT32 currentPosition, _COM_Outptr_ IUnknown** drawingEffect, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetDrawingEffect(currentPosition, drawingEffect, textRange); }
    STDMETHOD(GetInlineObject)(UINT32 currentPosition, _COM_Outptr_ IDWriteInlineObject** inlineObject, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetInlineObject(currentPosition, inlineObject, textRange); }
    STDMETHOD(GetTypography)(UINT32 currentPosition, _COM_Outptr_ IDWriteTypography** typography, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetTypography(currentPosition, typography, textRange); }
    STDMETHOD(GetLocaleNameLength)(UINT32 currentPosition, _Out_ UINT32* nameLength, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetLocaleNameLength(currentPosition, nameLength, textRange); }
    STDMETHOD(GetLocaleName)(UINT32 currentPosition, _Out_writes_z_(nameSize) WCHAR* localeName, UINT32 nameSize, _Out_opt_ DWRITE_TEXT_RANGE* textRange) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetLocaleName(currentPosition, localeName, nameSize, textRange); }
    STDMETHOD(Draw)(_In_opt_ void* clientDrawingContext, _In_ IDWriteTextRenderer* renderer, FLOAT originX, FLOAT originY) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->Draw(clientDrawingContext, renderer, originX, originY); }
    STDMETHOD(GetOverhangMetrics)(_Out_ DWRITE_OVERHANG_METRICS* overhangs) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetOverhangMetrics(overhangs); }
    STDMETHOD(GetClusterMetrics)(_Out_writes_opt_(maxClusterCount) DWRITE_CLUSTER_METRICS* clusterMetrics, UINT32 maxClusterCount, _Out_ UINT32* actualClusterCount) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->GetClusterMetrics(clusterMetrics, maxClusterCount, actualClusterCount); }
    STDMETHOD(DetermineMinWidth)(_Out_ FLOAT* minWidth) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->DetermineMinWidth(minWidth); }
    STDMETHOD(HitTestPoint)(FLOAT pointX, FLOAT pointY, _Out_ BOOL* isTrailingHit, _Out_ BOOL* isInside, _Out_ DWRITE_HIT_TEST_METRICS* hitTestMetrics) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->HitTestPoint(pointX, pointY, isTrailingHit, isInside, hitTestMetrics); }
    STDMETHOD(HitTestTextPosition)(UINT32 textPosition, BOOL isTrailingHit, _Out_ FLOAT* pointX, _Out_ FLOAT* pointY, _Out_ DWRITE_HIT_TEST_METRICS* hitTestMetrics) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->HitTestTextPosition(textPosition, isTrailingHit, pointX, pointY, hitTestMetrics); }
    STDMETHOD(HitTestTextRange)(UINT32 textPosition, UINT32 textLength, FLOAT originX, FLOAT originY, _Out_writes_opt_(maxHitTestMetricsCount) DWRITE_HIT_TEST_METRICS* hitTestMetrics, UINT32 maxHitTestMetricsCount, _Out_ UINT32* actualHitTestMetricsCount) noexcept override
    { Microsoft::WRL::ComPtr<IDWriteTextLayout> real; HRESULT hr = EnsureReal(real); if (FAILED(hr)) { return hr; } return real->HitTestTextRange(textPosition, textLength, originX, originY, hitTestMetrics, maxHitTestMetricsCount, actualHitTestMetricsCount); }
private:
    ~LazyDWriteTextLayout()
    {
        s_liveCount.fetch_sub(1, std::memory_order_relaxed);
    }

    // Returns the real layout in 'real'. Materializing makes the owner drop its reference to this object, which
    // may then be destroyed by the time we return, so callers must only use 'real' afterwards.
    HRESULT EnsureReal(Microsoft::WRL::ComPtr<IDWriteTextLayout>& real) noexcept
    {
        if (m_real)
        {
            real = m_real;
            return S_OK;
        }
        if (m_owner == nullptr || m_materialize == nullptr)
        {
            return E_UNEXPECTED;
        }
        s_materializeCount.fetch_add(1, std::memory_order_relaxed);
        AddRef();
        HRESULT hr = m_materialize(m_owner);
        if (SUCCEEDED(hr) && !m_real)
        {
            hr = E_UNEXPECTED;
        }
        real = m_real;
        Release();
        return hr;
    }

    long m_refCount = 1;
    void* m_owner;
    MaterializeCallback m_materialize;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> m_real;
    DWRITE_TEXT_METRICS m_metrics;
    std::vector<DWRITE_LINE_METRICS> m_lineMetrics;
    float m_maxWidth;
    float m_maxHeight;

    static inline std::atomic<uint64_t> s_liveCount{ 0 };
    static inline std::atomic<uint64_t> s_createdCount{ 0 };
    static inline std::atomic<uint64_t> s_materializeCount{ 0 };
};
