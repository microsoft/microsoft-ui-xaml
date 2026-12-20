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

    auto entry = std::find_if(m_entries.begin(), m_entries.end(), [&elementSize](const Entry& e) { return e.size == elementSize; });

    if (entry == m_entries.end())
    {
        m_entries.erase(
            std::remove_if(m_entries.begin(), m_entries.end(), [frameNumber](const Entry& e) { return frameNumber - e.lastUsedFrame > 1; }),
            m_entries.end());

        wrl::ComPtr<WUComp::ICompositionLinearGradientBrush> linearGradientBrush;
        IFCFAILFAST(compositor->CreateLinearGradientBrush(linearGradientBrush.ReleaseAndGetAddressOf()));
        if (XamlProfilerTracing::IsProfilerEnabled())
        {
            RenderingResourceDiagnostics::LogResourceCreated(RenderingResourceDiagnostics::ResourceKind::LinearGradientBrush);
        }

        Entry newEntry = { elementSize, nullptr, frameNumber };
        IFCFAILFAST(linearGradientBrush.As(&newEntry.brush));
        m_entries.push_back(std::move(newEntry));
        entry = m_entries.end() - 1;
    }

    entry->lastUsedFrame = frameNumber;
    return entry->brush;
}

void LinearGradientBrushMap::ReleaseDCompResources()
{
    m_entries.clear();
}