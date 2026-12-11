// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "ItemTemplateWrapper.h"
#include "BreadcrumbBarElementFactory.h"
#include "BreadcrumbBarItem.h"
#include "RecyclePool.h"

BreadcrumbElementFactory::BreadcrumbElementFactory(bool recycleItems) :
    m_recycleItems(recycleItems)
{
}

void BreadcrumbElementFactory::ClearRecyclePool()
{
    m_recyclePool.set(nullptr);
    m_recyclePoolSize = 0;
}

void BreadcrumbElementFactory::UserElementFactory(const winrt::IInspectable& newValue)
{
    if (auto dataTemplate = newValue.try_as<winrt::DataTemplate>())
    {
        m_itemTemplateWrapper = winrt::make<ItemTemplateWrapper>(dataTemplate);
    }
    else if (auto selector = newValue.try_as<winrt::DataTemplateSelector>())
    {
        m_itemTemplateWrapper = winrt::make<ItemTemplateWrapper>(selector);
    }
    else if (auto customElementFactory = newValue.try_as<winrt::IElementFactory>())
    {
        m_itemTemplateWrapper = customElementFactory;
    }
}

winrt::UIElement BreadcrumbElementFactory::GetElementCore(const winrt::ElementFactoryGetArgs& args)
{
    auto const newContent = [itemTemplateWrapper = m_itemTemplateWrapper, args]()
    {
        if (args.Data().try_as<winrt::BreadcrumbBarItem>())
        {
            return args.Data();
        }

        if (itemTemplateWrapper)
        {
            return itemTemplateWrapper.GetElement(args).as<winrt::IInspectable>();
        }
        return args.Data();
    }();
  
    // Element is already a BreadcrumbBarItem, so we just return it.
    if (auto const breadcrumbItem = newContent.try_as<winrt::BreadcrumbBarItem>())
    {
        // When the list has not changed the returned item is still a BreadcrumbBarItem but the
        // item is not reset, so we set the content here
        breadcrumbItem.Content(args.Data());
        return breadcrumbItem;
    }

    winrt::BreadcrumbBarItem newBreadcrumbBarItem{ nullptr };
    if (m_recycleItems && args.Data())
    {
        if (auto const recyclePool = m_recyclePool.get())
        {
            newBreadcrumbBarItem = recyclePool.TryGetElement(L"" /* key */).try_as<winrt::BreadcrumbBarItem>();
            if (newBreadcrumbBarItem)
            {
                --m_recyclePoolSize;
            }
        }
    }

    if (!newBreadcrumbBarItem)
    {
        newBreadcrumbBarItem = winrt::BreadcrumbBarItem{};
        winrt::get_self<BreadcrumbBarItem>(newBreadcrumbBarItem)->m_isFactoryCreated = m_recycleItems;
    }
    newBreadcrumbBarItem.Content(args.Data());

    // If a user provided item template exists, we pass the template down
    // to the ContentPresenter of the BreadcrumbBarItem.
    if (auto const itemTemplateWrapper = m_itemTemplateWrapper.try_as<ItemTemplateWrapper>())
    {
        winrt::get_self<BreadcrumbBarItem>(newBreadcrumbBarItem)->m_isContentTemplateSetByFactory = true;
        newBreadcrumbBarItem.ContentTemplate(itemTemplateWrapper->Template());
    }
    
    return newBreadcrumbBarItem;
}

void BreadcrumbElementFactory::RecycleElementCore(const winrt::ElementFactoryRecycleArgs& args)
{
    if (auto element = args.Element())
    {
        bool isEllipsisDropDownItem = false; // Use of isEllipsisDropDownItem is workaround for
        // crashing bug when attempting to show ellipsis dropdown after clicking one of its items.

        if (auto breadcrumbItem = element.try_as<winrt::BreadcrumbBarItem>())
        {
            auto breadcrumbItemImpl = winrt::get_self<BreadcrumbBarItem>(breadcrumbItem);
            isEllipsisDropDownItem = breadcrumbItemImpl->IsEllipsisDropDownItem();
            const bool canRecycle = m_recycleItems && breadcrumbItemImpl->m_isFactoryCreated &&
                !breadcrumbItemImpl->m_isEllipsisItem && !isEllipsisDropDownItem;

            breadcrumbItemImpl->ResetVisualProperties();

            if (canRecycle)
            {
                breadcrumbItem.Content(nullptr);
                if (breadcrumbItemImpl->m_isContentTemplateSetByFactory)
                {
                    breadcrumbItemImpl->m_isContentTemplateSetByFactory = false;
                    breadcrumbItem.ClearValue(winrt::ContentControl::ContentTemplateProperty());
                }
                breadcrumbItem.ClearValue(winrt::AutomationProperties::PositionInSetProperty());
                breadcrumbItem.ClearValue(winrt::AutomationProperties::SizeOfSetProperty());

                if (m_recyclePoolSize < s_maxRecyclePoolSize)
                {
                    auto recyclePool = m_recyclePool.get();
                    if (!recyclePool)
                    {
                        recyclePool = winrt::make<RecyclePool>();
                        m_recyclePool.set(recyclePool);
                    }
                    recyclePool.PutElement(breadcrumbItem, L"" /* key */);
                    ++m_recyclePoolSize;
                }
            }
        }

        if (m_itemTemplateWrapper && isEllipsisDropDownItem)
        {
            m_itemTemplateWrapper.RecycleElement(args);
        }
    }
}
