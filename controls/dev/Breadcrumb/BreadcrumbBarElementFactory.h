// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once
#include "common.h"
#include "ElementFactory.h"

class BreadcrumbElementFactory :
    public winrt::implements<BreadcrumbElementFactory, ElementFactory>
{
public:
    ForwardRefToBaseReferenceTracker(ElementFactory)

    BreadcrumbElementFactory(bool recycleItems = false);

    void UserElementFactory(const winrt::IInspectable& newValue);
    void ClearRecyclePool();
    winrt::UIElement GetElementCore(const winrt::ElementFactoryGetArgs& args) override;
    void RecycleElementCore(const winrt::ElementFactoryRecycleArgs& args) override;

private:
    static winrt::BreadcrumbBarItem CreateStandIn(const winrt::FrameworkElement& element, const winrt::BreadcrumbBarItem& item);

    // Enough for typical path depths; longer paths create the extra segments.
    static constexpr uint32_t s_maxRecyclePoolSize{ 16 };
    const bool m_recycleItems;
    uint32_t m_recyclePoolSize{};
    tracker_ref<winrt::RecyclePool> m_recyclePool{ this };
    winrt::IElementFactory m_itemTemplateWrapper{ nullptr };
};

