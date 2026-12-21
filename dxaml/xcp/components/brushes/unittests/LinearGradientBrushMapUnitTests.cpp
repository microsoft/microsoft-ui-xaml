// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "XamlLogging.h"
#include "LinearGradientBrushMapUnitTests.h"
#include "LinearGradientBrushMap.h"
#include <microsoft.ui.composition.h>

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Brushes {

class FakeLinearGradientBrush
    : public WUComp::ICompositionLinearGradientBrush
    , public WUComp::ICompositionBrush
{
public:
    explicit FakeLinearGradientBrush(_Inout_ UINT32* liveBrushCount) : m_liveBrushCount(liveBrushCount) { ++*m_liveBrushCount; }
    ~FakeLinearGradientBrush() { --*m_liveBrushCount; }

    STDMETHOD(QueryInterface)(REFIID iid, PVOID* pVoid) override
    {
        if (iid == __uuidof(IUnknown) || iid == __uuidof(IInspectable) || iid == __uuidof(WUComp::ICompositionLinearGradientBrush))
        {
            *pVoid = static_cast<WUComp::ICompositionLinearGradientBrush*>(this);
        }
        else if (iid == __uuidof(WUComp::ICompositionBrush))
        {
            *pVoid = static_cast<WUComp::ICompositionBrush*>(this);
        }
        else
        {
            *pVoid = nullptr;
            return E_NOINTERFACE;
        }

        AddRef();
        return S_OK;
    }

    STDMETHOD_(ULONG, AddRef)() override { return InterlockedIncrement(&m_refCount); }
    STDMETHOD_(ULONG, Release)() override
    {
        ULONG newRefCount = InterlockedDecrement(&m_refCount);
        if (newRefCount == 0) { delete this; }
        return newRefCount;
    }

    STDMETHOD(GetIids)(ULONG* iidCount, IID** iids) override { return E_NOTIMPL; }
    STDMETHOD(GetTrustLevel)(TrustLevel* trustLvl) override { return E_NOTIMPL; }
    STDMETHOD(GetRuntimeClassName)(HSTRING* pClassName) override { return E_NOTIMPL; }

    STDMETHOD(get_EndPoint)(wfn::Vector2* value) override { return E_NOTIMPL; }
    STDMETHOD(put_EndPoint)(wfn::Vector2 value) override { return E_NOTIMPL; }
    STDMETHOD(get_StartPoint)(wfn::Vector2* value) override { return E_NOTIMPL; }
    STDMETHOD(put_StartPoint)(wfn::Vector2 value) override { return E_NOTIMPL; }

private:
    ULONG m_refCount { 1 };
    UINT32* m_liveBrushCount;
};

class FakeGradientCompositor
    : public WUComp::ICompositor4
{
public:
    STDMETHOD(QueryInterface)(REFIID iid, PVOID* pVoid) override { *pVoid = nullptr; return E_NOINTERFACE; }
    STDMETHOD_(ULONG, AddRef)() override { return InterlockedIncrement(&m_refCount); }
    STDMETHOD_(ULONG, Release)() override
    {
        ULONG newRefCount = InterlockedDecrement(&m_refCount);
        if (newRefCount == 0) { delete this; }
        return newRefCount;
    }

    STDMETHOD(GetIids)(ULONG* iidCount, IID** iids) override { return E_NOTIMPL; }
    STDMETHOD(GetTrustLevel)(TrustLevel* trustLvl) override { return E_NOTIMPL; }
    STDMETHOD(GetRuntimeClassName)(HSTRING* pClassName) override { return E_NOTIMPL; }

    STDMETHOD(CreateColorGradientStop)(WUComp::ICompositionColorGradientStop** result) override { return E_NOTIMPL; }
    STDMETHOD(CreateColorGradientStopWithOffsetAndColor)(FLOAT offset, wu::Color color, WUComp::ICompositionColorGradientStop** result) override { return E_NOTIMPL; }
    STDMETHOD(CreateSpringScalarAnimation)(WUComp::ISpringScalarNaturalMotionAnimation** result) override { return E_NOTIMPL; }
    STDMETHOD(CreateSpringVector2Animation)(WUComp::ISpringVector2NaturalMotionAnimation** result) override { return E_NOTIMPL; }
    STDMETHOD(CreateSpringVector3Animation)(WUComp::ISpringVector3NaturalMotionAnimation** result) override { return E_NOTIMPL; }

    STDMETHOD(CreateLinearGradientBrush)(WUComp::ICompositionLinearGradientBrush** result) override
    {
        m_createdBrushCount++;
        *result = new FakeLinearGradientBrush(&m_liveBrushCount);
        return S_OK;
    }

    UINT32 m_createdBrushCount = 0;
    UINT32 m_liveBrushCount = 0;

private:
    ULONG m_refCount { 1 };
};

static XRECTF BoundsOfSize(float width, float height)
{
    return { 0.0f, 0.0f, width, height };
}

void LinearGradientBrushMapUnitTests::ValidateBrushIsSharedBySameSize()
{
    wrl::ComPtr<FakeGradientCompositor> compositor;
    compositor.Attach(new FakeGradientCompositor());

    {
        LinearGradientBrushMap map;

        LOG_OUTPUT(L"> Frame 1: two elements of 100x50 and one of 200x50 render.");
        wrl::ComPtr<WUComp::ICompositionBrush> brushA1 = map.GetBrush(BoundsOfSize(100, 50), compositor.Get(), 1);
        wrl::ComPtr<WUComp::ICompositionBrush> brushB = map.GetBrush(BoundsOfSize(200, 50), compositor.Get(), 1);
        wrl::ComPtr<WUComp::ICompositionBrush> brushA2 = map.GetBrush(BoundsOfSize(100, 50), compositor.Get(), 1);
        VERIFY_ARE_EQUAL(brushA1.Get(), brushA2.Get());
        VERIFY_ARE_NOT_EQUAL(brushA1.Get(), brushB.Get());
        VERIFY_ARE_EQUAL(2u, compositor->m_createdBrushCount);

        LOG_OUTPUT(L"> Frame 2: a third element of 100x50 renders and reuses the brush, a new size gets a new brush.");
        wrl::ComPtr<WUComp::ICompositionBrush> brushA3 = map.GetBrush(BoundsOfSize(100, 50), compositor.Get(), 2);
        VERIFY_ARE_EQUAL(brushA1.Get(), brushA3.Get());
        wrl::ComPtr<WUComp::ICompositionBrush> brushC = map.GetBrush(BoundsOfSize(300, 50), compositor.Get(), 2);
        VERIFY_ARE_EQUAL(3u, compositor->m_createdBrushCount);

        LOG_OUTPUT(L"> The 200x50 and 300x50 elements go away. ReleaseDCompResources frees their brushes; the 100x50 elements keep theirs.");
        brushB = nullptr;
        brushC = nullptr;
        map.ReleaseDCompResources();
        VERIFY_ARE_EQUAL(1u, compositor->m_liveBrushCount);

        LOG_OUTPUT(L"> The next element of 100x50 gets a new brush.");
        wrl::ComPtr<WUComp::ICompositionBrush> brushA4 = map.GetBrush(BoundsOfSize(100, 50), compositor.Get(), 3);
        VERIFY_ARE_NOT_EQUAL(brushA1.Get(), brushA4.Get());
        VERIFY_ARE_EQUAL(4u, compositor->m_createdBrushCount);
    }

    VERIFY_ARE_EQUAL(0u, compositor->m_liveBrushCount);
}

void LinearGradientBrushMapUnitTests::ValidateBrushesOfOldSizesAreReleased()
{
    wrl::ComPtr<FakeGradientCompositor> compositor;
    compositor.Attach(new FakeGradientCompositor());

    LinearGradientBrushMap map;
    const XUINT32 frameCount = 100;

    LOG_OUTPUT(L"> Resize an element by one pixel every frame, %u times. The visual keeps only the brush of its current size.", frameCount);
    wrl::ComPtr<WUComp::ICompositionBrush> brushOnVisual;
    for (XUINT32 frame = 1; frame <= frameCount; frame++)
    {
        brushOnVisual = map.GetBrush(BoundsOfSize(500.0f + frame, 400), compositor.Get(), frame);
    }

    VERIFY_ARE_EQUAL(frameCount, compositor->m_createdBrushCount);

    LOG_OUTPUT(L"> Only the brushes of a few recent sizes are still alive, not one for each of the %u sizes.", frameCount);
    VERIFY_IS_LESS_THAN(compositor->m_liveBrushCount, 20u);

    LOG_OUTPUT(L"> The current size still gets the brush that's on the visual.");
    wrl::ComPtr<WUComp::ICompositionBrush> brush = map.GetBrush(BoundsOfSize(500.0f + frameCount, 400), compositor.Get(), frameCount + 1);
    VERIFY_ARE_EQUAL(brushOnVisual.Get(), brush.Get());
    VERIFY_ARE_EQUAL(frameCount, compositor->m_createdBrushCount);
}

void LinearGradientBrushMapUnitTests::ValidateFewSizesAreKeptAcrossFrames()
{
    wrl::ComPtr<FakeGradientCompositor> compositor;
    compositor.Attach(new FakeGradientCompositor());

    LinearGradientBrushMap map;

    LOG_OUTPUT(L"> Frame 1: elements of 10 different widths render. Their visuals keep the brushes.");
    std::vector<wrl::ComPtr<WUComp::ICompositionBrush>> shown;
    for (int i = 0; i < 10; i++)
    {
        shown.push_back(map.GetBrush(BoundsOfSize(100.0f + i, 32), compositor.Get(), 1));
    }

    LOG_OUTPUT(L"> Frame 1000: an element of a new width renders.");
    wrl::ComPtr<WUComp::ICompositionBrush> other = map.GetBrush(BoundsOfSize(300, 32), compositor.Get(), 1000);
    VERIFY_ARE_EQUAL(11u, compositor->m_createdBrushCount);

    LOG_OUTPUT(L"> Frame 1001: new elements of the first widths still share the brushes from frame 1.");
    for (int i = 0; i < 10; i++)
    {
        VERIFY_ARE_EQUAL(shown[i].Get(), map.GetBrush(BoundsOfSize(100.0f + i, 32), compositor.Get(), 1001).Get());
    }
    VERIFY_ARE_EQUAL(11u, compositor->m_createdBrushCount);
}

void LinearGradientBrushMapUnitTests::ValidateDroppedBrushStaysAliveOnItsVisual()
{
    wrl::ComPtr<FakeGradientCompositor> compositor;
    compositor.Attach(new FakeGradientCompositor());

    LinearGradientBrushMap map;

    LOG_OUTPUT(L"> Frame 1: elements of 20 different widths render. Their visuals keep the brushes.");
    std::vector<wrl::ComPtr<WUComp::ICompositionBrush>> shown;
    for (int i = 0; i < 20; i++)
    {
        shown.push_back(map.GetBrush(BoundsOfSize(100.0f + i, 32), compositor.Get(), 1));
    }
    VERIFY_ARE_EQUAL(20u, compositor->m_liveBrushCount);

    LOG_OUTPUT(L"> Frame 10: an element of a new width renders. The map drops the 20 older sizes, but the brushes stay alive on their visuals.");
    wrl::ComPtr<WUComp::ICompositionBrush> newWidth = map.GetBrush(BoundsOfSize(300, 32), compositor.Get(), 10);
    VERIFY_ARE_EQUAL(21u, compositor->m_liveBrushCount);

    LOG_OUTPUT(L"> A new element of the first width gets its own brush; the shown one is unchanged.");
    wrl::ComPtr<WUComp::ICompositionBrush> firstWidthAgain = map.GetBrush(BoundsOfSize(100, 32), compositor.Get(), 10);
    VERIFY_ARE_NOT_EQUAL(shown[0].Get(), firstWidthAgain.Get());
    VERIFY_ARE_EQUAL(22u, compositor->m_liveBrushCount);

    LOG_OUTPUT(L"> The 20 elements go away. Their brushes are freed; only the two the map holds stay alive.");
    shown.clear();
    VERIFY_ARE_EQUAL(2u, compositor->m_liveBrushCount);
}
} } } } } }
