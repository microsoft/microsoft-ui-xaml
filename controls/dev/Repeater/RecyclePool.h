// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "RecyclePool.g.h"

// For MuxFinal builds we don't include RecyclePool in the WinMD
// and we use custom definition of the dependency properties
#ifdef MUX_PRERELEASE
#include "RecyclePool.properties.h"
#endif

class RecyclePool :
    public ReferenceTracker<RecyclePool, winrt::implementation::RecyclePoolT, winrt::composing>
#ifdef MUX_PRERELEASE
    , public RecyclePoolProperties
#endif
{
public:
    RecyclePool();

#ifndef MUX_PRERELEASE
    // We're using this runtime instance in a place that it might leak out and .NET Core gets upset when
    // it sees types not in the public surface area. Return object since no one needs to know the real type.
    hstring GetRuntimeClassName() const
    {
        return winrt::hstring_name_of<winrt::IInspectable>();
    }
#endif

#pragma region IRecyclePool
    void PutElement(
        winrt::UIElement const& element,
        winrt::hstring const& key);
    void PutElement(
        winrt::UIElement const& element,
        winrt::hstring const& key,
        winrt::UIElement const& owner);
    winrt::UIElement TryGetElement(
        winrt::hstring const& key);
    winrt::UIElement TryGetElement(
        winrt::hstring const& key,
        winrt::UIElement const& owner);
#pragma endregion

#pragma region IRecyclePoolOverrides
    void PutElementCore(
        winrt::UIElement const& element,
        winrt::hstring const& key,
        winrt::UIElement const& owner);
    winrt::UIElement TryGetElementCore(
        winrt::hstring const& key,
        winrt::UIElement const& owner);
#pragma endregion

#pragma region IRecyclePoolStatics 
    static winrt::DependencyProperty ReuseKeyProperty() { return s_reuseKeyProperty; }
    static winrt::hstring GetReuseKey(winrt::UIElement const& element);
    static void SetReuseKey(winrt::UIElement const& element, winrt::hstring const& value);

#ifndef MUX_PRERELEASE
    static winrt::DependencyProperty PoolInstanceProperty() { return s_PoolInstanceProperty; }
#endif
    static winrt::RecyclePool GetPoolInstance(winrt::DataTemplate const& dataTemplate);
    static void SetPoolInstance(winrt::DataTemplate const& dataTemplate, winrt::RecyclePool const& recyclePool);
#pragma endregion

    static void EnsureProperties();
    static void ClearProperties();

    /* internal */
    static winrt::DataTemplate GetOriginTemplate(winrt::UIElement const& element);
    static void SetOriginTemplate(winrt::UIElement const& element, winrt::DataTemplate const& value);

private:
#ifndef MUX_PRERELEASE
    static GlobalDependencyProperty s_PoolInstanceProperty;
#endif
    static GlobalDependencyProperty s_reuseKeyProperty;
    static GlobalDependencyProperty s_originTemplateProperty;

    winrt::Panel EnsureOwnerIsPanelOrNull(const winrt::UIElement& owner);

    // The pool holds a weak reference to the owner. When the element is still one of the owner's
    // children, the owner keeps it alive, so the pool only holds a weak reference to the element too.
    // Strong references would create cycles such as DataTemplate -> pool -> owner -> ItemTemplate ->
    // DataTemplate that are never broken in apps without a garbage collector. An element that is not
    // a child of its owner (or has no owner) is held strongly, because the pool may be its only holder.
    struct ElementInfo
    {
        ElementInfo(const ITrackerHandleManager* refManager, const winrt::UIElement& element, const winrt::Panel& owner)
            :ElementInfo(refManager, element, owner, IsChildOf(element, owner)) {}

        ElementInfo(const ITrackerHandleManager* refManager, const winrt::UIElement& element, const winrt::Panel& owner, bool isChildOfOwner)
            :m_element(refManager, isChildOfOwner ? nullptr : element),
            m_weakElement(isChildOfOwner ? winrt::make_weak(element) : nullptr),
            m_owner(owner ? winrt::make_weak(owner) : nullptr) {}

        static bool IsChildOf(const winrt::UIElement& element, const winrt::Panel& owner)
        {
            if (!owner || !element)
            {
                return false;
            }

            // VisualTreeHelper::GetParent only returns the parent of an element in the live tree.
            if (auto const parent = winrt::VisualTreeHelper::GetParent(element))
            {
                return parent == owner;
            }

            unsigned int index = 0;
            return owner.Children().IndexOf(element, index);
        }

        winrt::UIElement Element() const { return m_element ? m_element.get() : m_weakElement.get(); };
        winrt::Panel Owner() const { return m_owner.get(); };
        // The element can outlive the owner, for example when the app keeps it. It can then still be in the owner's
        // Children, because an owner released on another thread is destroyed later on the UI thread.
        bool IsChildOfReleasedOwner() const { return m_weakElement && !m_owner.get(); }

    private:
        tracker_ref<winrt::UIElement> m_element;
        winrt::weak_ref<winrt::UIElement> m_weakElement{ nullptr };
        winrt::weak_ref<winrt::Panel> m_owner{ nullptr };
    };

    std::map<winrt::hstring /*key*/, std::vector<ElementInfo>> m_elements;
};
