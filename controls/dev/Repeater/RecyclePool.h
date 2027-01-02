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
    void RemoveElement(winrt::UIElement const& element);

private:
#ifndef MUX_PRERELEASE
    static GlobalDependencyProperty s_PoolInstanceProperty;
#endif
    static GlobalDependencyProperty s_reuseKeyProperty;
    static GlobalDependencyProperty s_originTemplateProperty;

    winrt::Panel EnsureOwnerIsPanelOrNull(const winrt::UIElement& owner);

    // The pool must not keep an ItemsRepeater alive, because it can live longer than the repeater. For example, it does when
    // it is attached to a DataTemplate in the application's resources. So it only has a weak reference to an owner that is an
    // ItemsRepeater. A recycled element usually stays a child of its repeater. In that case the pool doesn't keep the element
    // alive either, because the element can reference the repeater, or the page around it, and it isn't usable without it.
    //
    // Any other owner is tracked, and so is its element. XAML can recreate the object behind a panel or an element without
    // custom state while it is still in the tree, and that would clear the weak reference. That doesn't happen to an
    // ItemsRepeater, which is a composed type, or to its children, which have a VirtualizationInfo.
    struct ElementInfo
    {
        ElementInfo(const ITrackerHandleManager* refManager, const winrt::UIElement& element, const winrt::Panel& owner);

        // Null when an element that was only kept alive by its owner is gone.
        winrt::UIElement Element() const { return m_weakElement ? m_weakElement.get() : m_element.get(); }

        // Null when there was no owner, or when the owner is gone. HasOwner tells them apart.
        winrt::Panel Owner() const { return m_weakOwner ? m_weakOwner.get() : m_owner.get(); }
        bool HasOwner() const { return m_weakOwner || m_owner; }

        // An element whose owner is gone can't be reused, even when something else keeps it alive: the owner may not be
        // destroyed yet, and the element would still be its child.
        bool IsExpired() const { return !Element() || (HasOwner() && !Owner()); }

    private:
        tracker_ref<winrt::UIElement> m_element;
        tracker_ref<winrt::Panel> m_owner;
        winrt::weak_ref<winrt::UIElement> m_weakElement{ nullptr };
        winrt::weak_ref<winrt::Panel> m_weakOwner{ nullptr };
    };

    std::map<winrt::hstring /*key*/, std::vector<ElementInfo>> m_elements;
};
