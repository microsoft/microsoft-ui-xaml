// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include <pch.h>
#include <common.h>
#include "ItemsRepeater.common.h"
#include "RecyclePool.h"

RecyclePool::ElementInfo::ElementInfo(
    const ITrackerHandleManager* refManager,
    const winrt::UIElement& element,
    const winrt::Panel& owner) :
    m_element(refManager),
    m_owner(refManager)
{
    if (owner.try_as<winrt::ItemsRepeater>())
    {
        m_weakOwner = winrt::make_weak(owner);

        // A custom element factory can put any element in the pool, for example the content of the recycled element. The
        // repeater doesn't necessarily keep that one alive. GetParent avoids a search through all the children, but it
        // returns null outside of the live tree.
        unsigned int childIndex = 0;
        if (element &&
            (CachedVisualTreeHelpers::GetParent(element) == static_cast<winrt::DependencyObject>(owner) ||
                owner.Children().IndexOf(element, childIndex)))
        {
            m_weakElement = winrt::make_weak(element);
            return;
        }
    }
    else
    {
        m_owner.set(owner);
    }

    m_element.set(element);
}

#pragma region IRecyclePool

void RecyclePool::PutElement(
    winrt::UIElement const& element,
    winrt::hstring const& key)
{
    PutElementCore(element, key, nullptr /* owner */);
}

void RecyclePool::PutElement(
    winrt::UIElement const& element,
    winrt::hstring const& key,
    winrt::UIElement const& owner)
{
    PutElementCore(element, key, owner);
}

winrt::UIElement RecyclePool::TryGetElement(
    winrt::hstring const& key)
{
    return TryGetElementCore(key, nullptr /* owner */);
}

winrt::UIElement RecyclePool::TryGetElement(
    winrt::hstring const& key,
    winrt::UIElement const& owner)
{
    return TryGetElementCore(key, owner);
}

#pragma endregion

#pragma region IRecyclePoolOverrides

void RecyclePool::PutElementCore(
    winrt::UIElement const& element,
    winrt::hstring const& key,
    winrt::UIElement const& owner)
{

    const auto& winrtKey = key;
    const auto iterator = m_elements.find(winrtKey);
    const auto& winrtOwner = owner;
    auto winrtOwnerAsPanel = EnsureOwnerIsPanelOrNull(winrtOwner);

    ElementInfo elementInfo{ this /* refManager */, element, winrtOwnerAsPanel };

    if (iterator != m_elements.end())
    {
        iterator->second.emplace_back(std::move(elementInfo));
    }
    else
    {
        std::vector<ElementInfo> pool;
        pool.emplace_back(elementInfo);
        m_elements.emplace(winrtKey, std::move(pool));
    }
}

winrt::UIElement RecyclePool::TryGetElementCore(
    winrt::hstring const& key,
    winrt::UIElement const& owner)
{
    const auto iterator = m_elements.find(key);
    if (iterator != m_elements.end())
    {
        auto& elements = iterator->second;
        winrt::UIElement element{ nullptr };
        winrt::Panel elementOwner{ nullptr };
        auto selected = elements.end();
        bool hasExpiredElements = false;

        // Prefer an element from the same owner or with no owner so that we don't incur
        // the enter/leave cost during recycling. Otherwise use the last element.
        // TODO: prioritize elements with the same owner to those without an owner.
        for (auto iter = elements.begin(); iter != elements.end(); ++iter)
        {
            auto const candidate = iter->Element();
            auto const candidateOwner = iter->Owner();

            // This is the same check as IsExpired, but on the resolved references. Nothing can release those any more.
            if (!candidate || (iter->HasOwner() && !candidateOwner))
            {
                hasExpiredElements = true;
                continue;
            }

            element = candidate;
            elementOwner = candidateOwner;
            selected = iter;

            if (!candidateOwner || candidateOwner == owner)
            {
                break;
            }
        }

        if (element)
        {
            elements.erase(selected);
        }

        if (hasExpiredElements)
        {
            elements.erase(
                std::remove_if(elements.begin(), elements.end(), [](const ElementInfo& elementInfo) { return elementInfo.IsExpired(); }),
                elements.end());
        }

        if (element)
        {
            auto const ownerAsPanel = EnsureOwnerIsPanelOrNull(owner);
            if (elementOwner && elementOwner != ownerAsPanel)
            {
                // Element is still under its parent. remove it from its parent.
                auto const children = elementOwner.Children();
                unsigned int childIndex = 0;
                if (!children.IndexOf(element, childIndex))
                {
                    throw winrt::hresult_error(E_FAIL, L"ItemsRepeater's child not found in its Children collection.");
                }

                children.RemoveAt(childIndex);
            }

            return element;
        }
    }

    return nullptr;
}


#pragma endregion

void RecyclePool::RemoveElement(winrt::UIElement const& element)
{
    for (auto& entry : m_elements)
    {
        auto& elements = entry.second;
        for (auto iter = elements.begin(); iter != elements.end();)
        {
            if (iter->Element() != element)
            {
                ++iter;
                continue;
            }

            if (auto const panel = iter->Owner())
            {
                unsigned int childIndex = 0;
                if (panel.Children().IndexOf(element, childIndex))
                {
                    panel.Children().RemoveAt(childIndex);
                }
            }
            iter = elements.erase(iter);
        }
    }
}

winrt::Panel RecyclePool::EnsureOwnerIsPanelOrNull(const winrt::UIElement& owner)
{
    winrt::Panel ownerAsPanel = nullptr;
    if (owner)
    {
        ownerAsPanel = owner.try_as<winrt::Panel>();
        if (!ownerAsPanel)
        {
            throw winrt::hresult_error(E_FAIL, L"owner must to be a Panel or null.");
        }
    }

    return ownerAsPanel;
}
