// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "ItemsRepeater.common.h"
#include "RepeaterLayoutContext.h"
#include "ItemsRepeater.h"

RepeaterLayoutContext::RepeaterLayoutContext(const winrt::ItemsRepeater& owner)
{
    m_owner = winrt::make_weak(owner);
}

#pragma region ILayoutContext

int32_t RepeaterLayoutContext::ItemCountCore()
{
    // The app can keep this context, or a children collection that reads it, for longer than the ItemsRepeater.
    if (auto owner = GetOwner())
    {
        if (auto dataSource = owner.ItemsSourceView())
        {
            return dataSource.Count();
        }
    }
    return 0;
}

winrt::UIElement RepeaterLayoutContext::GetOrCreateElementAtCore(int index, winrt::ElementRealizationOptions const& options)
{
    auto owner = GetOwner();
    if (!owner)
    {
        throw winrt::hresult_out_of_bounds();
    }

    return winrt::get_self<ItemsRepeater>(owner)->GetElementImpl(index,
        (options & winrt::ElementRealizationOptions::ForceCreate) == winrt::ElementRealizationOptions::ForceCreate,
        (options & winrt::ElementRealizationOptions::SuppressAutoRecycle) == winrt::ElementRealizationOptions::SuppressAutoRecycle);
}

winrt::IInspectable RepeaterLayoutContext::LayoutStateCore()
{
    if (auto owner = GetOwner())
    {
        return winrt::get_self<ItemsRepeater>(owner)->LayoutState();
    }
    return winrt::IInspectable{ nullptr };
}

void RepeaterLayoutContext::LayoutStateCore(winrt::IInspectable const& value)
{
    winrt::get_self<ItemsRepeater>(GetOwner())->LayoutState(value);
}

#pragma endregion

#pragma region IVirtualizingLayoutContextOverrides

winrt::IInspectable RepeaterLayoutContext::GetItemAtCore(
    int index)
{
    return GetOwner().ItemsSourceView().GetAt(index);
}

void RepeaterLayoutContext::RecycleElementCore(winrt::UIElement const& element)
{
    auto owner = winrt::get_self<ItemsRepeater>(GetOwner());
    ITEMSREPEATER_TRACE_INFO_DBG(nullptr, TRACE_MSG_METH_STR_INT, METH_NAME, this, L"RecycleElement:", owner->GetElementIndex(element));
    owner->ClearElementImpl(element);
}

winrt::Rect RepeaterLayoutContext::VisibleRectCore()
{
    return winrt::get_self<ItemsRepeater>(GetOwner())->VisibleWindow();
}

winrt::Rect RepeaterLayoutContext::RealizationRectCore()
{
    return winrt::get_self<ItemsRepeater>(GetOwner())->RealizationWindow();
}

int32_t RepeaterLayoutContext::RecommendedAnchorIndexCore()
{
    int anchorIndex = -1;
    auto repeater = winrt::get_self<ItemsRepeater>(GetOwner());
    auto anchor = repeater->SuggestedAnchor();
    if (anchor)
    {
        anchorIndex = repeater->GetElementIndex(anchor);
    }

    return anchorIndex;
}

winrt::Point RepeaterLayoutContext::LayoutOriginCore()
{
    return winrt::get_self<ItemsRepeater>(GetOwner())->LayoutOrigin();
}

void RepeaterLayoutContext::LayoutOriginCore(winrt::Point const& value)
{
    winrt::get_self<ItemsRepeater>(GetOwner())->LayoutOrigin(value);
}

#pragma endregion

winrt::ItemsRepeater RepeaterLayoutContext::GetOwner()
{
    return m_owner.get();
}
