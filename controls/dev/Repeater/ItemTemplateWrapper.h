// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "common.h"

struct __declspec(uuid("AEB6098B-F250-43C2-927D-7CAC90311F55")) IItemTemplateWrapperTag : ::IUnknown {};

class ItemTemplateWrapper :
    public winrt::implements<ItemTemplateWrapper, winrt::IElementFactory, IItemTemplateWrapperTag>
{
public:
    ItemTemplateWrapper(winrt::DataTemplate const& dataTemplate);
    ItemTemplateWrapper(winrt::DataTemplateSelector const& dataTemplateSelector);

    winrt::DataTemplate Template();
    void Template(winrt::DataTemplate const& value);

    winrt::DataTemplateSelector TemplateSelector();
    void TemplateSelector(winrt::DataTemplateSelector const& value);

    // Enables reference tracking for m_dataTemplate and m_dataTemplateSelector using the
    // provided owner's ITrackerHandleManager. This makes them visible to the XAML reference
    // tracker, allowing cycle detection and breaking when they can reach the owner, for example:
    //   ItemsRepeater → ItemTemplateWrapper → DataTemplateSelector → Page → ItemsRepeater
    // The owner must outlive this object, because the tracker_refs use it until they are destroyed.
    // Same pattern as ViewManager::PinnedElementInfo.
    // Must be called after construction (cannot be done in constructor because
    // winrt::make doesn't support ITrackerHandleManager* as first argument).
    void EnableTracking(const ITrackerHandleManager* owner);

#pragma region IElementFactory
    winrt::UIElement GetElement(winrt::ElementFactoryGetArgs const& args);
    void RecycleElement(winrt::ElementFactoryRecycleArgs const& args);
#pragma endregion

private:
    winrt::DataTemplate m_dataTemplate{ nullptr };
    winrt::DataTemplateSelector m_dataTemplateSelector{ nullptr };
    // When EnableTracking is called, these tracker_refs take over from the fields above.
    // They use the caller's ITrackerHandleManager so the XAML reference tracker can walk
    // the references and break cycles.
    std::optional<tracker_ref<winrt::DataTemplate>> m_trackedDataTemplate;
    std::optional<tracker_ref<winrt::DataTemplateSelector>> m_trackedDataTemplateSelector;
    bool m_isTracking{ false };

    winrt::DataTemplate GetDataTemplate() const;
    winrt::DataTemplateSelector GetDataTemplateSelector() const;
};

inline winrt::com_ptr<ItemTemplateWrapper> TryGetItemTemplateWrapper(winrt::IElementFactory const& value)
{
    if (auto tag = value.try_as<IItemTemplateWrapperTag>())
    {
        return winrt::get_self<ItemTemplateWrapper>(tag)->get_strong();
    }

    return nullptr;
}
