// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include <RenderingResourceDiagnostics.h>
#include <XamlProfilerTracing.h>
#include "LinearGradientBrushMap.h"

#include <microsoft.ui.composition.h>

wrl::ComPtr<WUComp::ICompositionBrush> LinearGradientBrushMap::GetBrush(
    _In_ const XRECTF& brushBounds,
    _In_ WUComp::ICompositor4* compositor,
    XUINT32 frameNumber)
{
    XSIZEF elementSize = { brushBounds.Width, brushBounds.Height };

    auto entry = m_entries.find(elementSize);

    if (entry == m_entries.end())
    {
        // Elements request their brush only when they're re-rendered, so a brush that wasn't requested lately can still be
        // in use. Drop only the brushes nobody else holds, at most once per frame.
        if (!m_hasReleased || m_lastReleaseFrame != frameNumber)
        {
            ReleaseUnusedBrushes();
            m_lastReleaseFrame = frameNumber;
            m_hasReleased = true;
        }

        wrl::ComPtr<WUComp::ICompositionLinearGradientBrush> linearGradientBrush;
        IFCFAILFAST(compositor->CreateLinearGradientBrush(linearGradientBrush.ReleaseAndGetAddressOf()));
        if (XamlProfilerTracing::IsProfilerEnabled())
        {
            RenderingResourceDiagnostics::LogResourceCreated(RenderingResourceDiagnostics::ResourceKind::LinearGradientBrush);
        }

        wrl::ComPtr<WUComp::ICompositionBrush> gradientAsCBrush;
        IFCFAILFAST(linearGradientBrush.As(&gradientAsCBrush));
        entry = m_entries.emplace(elementSize, std::move(gradientAsCBrush)).first;
    }

    return entry->second;
}

void LinearGradientBrushMap::ReleaseUnusedBrushes()
{
    for (auto it = m_entries.begin(); it != m_entries.end();)
    {
        // The visuals that render a brush hold references to it. If the map's reference is the only one, no element uses it.
        IUnknown* brush = it->second.Get();
        brush->AddRef();
        const ULONG references = brush->Release();
        it = (references == 1) ? m_entries.erase(it) : std::next(it);
    }
}

void LinearGradientBrushMap::ReleaseDCompResources()
{
    m_entries.clear();
}