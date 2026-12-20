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
        VERIFY_ARE_EQUAL(static_cast<size_t>(3), map.m_entries.size());

        LOG_OUTPUT(L"> ReleaseDCompResources drops every brush the map holds.");
        map.ReleaseDCompResources();
        VERIFY_ARE_EQUAL(static_cast<size_t>(0), map.m_entries.size());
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

    LOG_OUTPUT(L"> Only the brushes of the last two sizes may still be alive.");
    VERIFY_IS_LESS_THAN_OR_EQUAL(map.m_entries.size(), static_cast<size_t>(2));
    VERIFY_IS_LESS_THAN_OR_EQUAL(compositor->m_liveBrushCount, 2u);

    LOG_OUTPUT(L"> The current size still gets the brush that's on the visual.");
    wrl::ComPtr<WUComp::ICompositionBrush> brush = map.GetBrush(BoundsOfSize(500.0f + frameCount, 400), compositor.Get(), frameCount + 1);
    VERIFY_ARE_EQUAL(brushOnVisual.Get(), brush.Get());
    VERIFY_ARE_EQUAL(frameCount, compositor->m_createdBrushCount);
}

void LinearGradientBrushMapUnitTests::ValidateBrushInUseIsSharedAcrossFrames()
{
    wrl::ComPtr<FakeGradientCompositor> compositor;
    compositor.Attach(new FakeGradientCompositor());

    LinearGradientBrushMap map;

    LOG_OUTPUT(L"> Frame 1: an element of 100x50 renders, then isn't re-rendered. Its visual keeps the brush.");
    wrl::ComPtr<WUComp::ICompositionBrush> brushA = map.GetBrush(BoundsOfSize(100, 50), compositor.Get(), 1);

    LOG_OUTPUT(L"> Frames 3 and 5: elements of other sizes render.");
    wrl::ComPtr<WUComp::ICompositionBrush> brushB = map.GetBrush(BoundsOfSize(200, 50), compositor.Get(), 3);
    wrl::ComPtr<WUComp::ICompositionBrush> brushC = map.GetBrush(BoundsOfSize(300, 50), compositor.Get(), 5);
    VERIFY_ARE_EQUAL(3u, compositor->m_createdBrushCount);

    LOG_OUTPUT(L"> Frame 6: a new element of 100x50 shares the brush of the first one.");
    wrl::ComPtr<WUComp::ICompositionBrush> brushA2 = map.GetBrush(BoundsOfSize(100, 50), compositor.Get(), 6);
    VERIFY_ARE_EQUAL(brushA.Get(), brushA2.Get());
    VERIFY_ARE_EQUAL(3u, compositor->m_createdBrushCount);

    LOG_OUTPUT(L"> Frame 7: the 200x50 element was removed. A new size drops its unused brush and keeps the ones in use.");
    brushB = nullptr;
    wrl::ComPtr<WUComp::ICompositionBrush> brushD = map.GetBrush(BoundsOfSize(400, 50), compositor.Get(), 7);
    VERIFY_ARE_EQUAL(static_cast<size_t>(3), map.m_entries.size());
    VERIFY_ARE_EQUAL(3u, compositor->m_liveBrushCount);
    VERIFY_ARE_EQUAL(brushC.Get(), map.GetBrush(BoundsOfSize(300, 50), compositor.Get(), 7).Get());
}

} } } } } }
