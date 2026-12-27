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

// The first text that the element shows. A collapsed part shows none, and the glyph of an icon
// is a text too, but one that isn't there for reading.
static winrt::hstring FindShownText(const winrt::UIElement& element)
{
    if (element.Visibility() == winrt::Visibility::Collapsed)
    {
        return {};
    }

    if (auto const textBlock = element.try_as<winrt::TextBlock>())
    {
        if (winrt::AutomationProperties::GetAccessibilityView(textBlock) != winrt::AccessibilityView::Raw)
        {
            return textBlock.Text();
        }
    }

    auto const childCount = winrt::VisualTreeHelper::GetChildrenCount(element);
    for (int i = 0; i < childCount; ++i)
    {
        if (auto const child = winrt::VisualTreeHelper::GetChild(element, i).try_as<winrt::UIElement>())
        {
            auto const text = FindShownText(child);
            if (!text.empty())
            {
                return text;
            }
        }
    }

    return {};
}

// Creates another item with the content of the given one, for an element that has to stay where it is.
winrt::BreadcrumbBarItem BreadcrumbElementFactory::CreateStandIn(const winrt::FrameworkElement& element, const winrt::BreadcrumbBarItem& item)
{
    auto const standIn = winrt::BreadcrumbBarItem{};
    winrt::get_self<BreadcrumbBarItem>(standIn)->m_representedElement.set(element);

    auto const content = item.Content();
    if (auto const contentElement = content.try_as<winrt::FrameworkElement>())
    {
        // The content can't be in both items either, so show the first text in it, or else a name.
        auto text = FindShownText(contentElement);
        if (text.empty())
        {
            text = winrt::AutomationProperties::GetName(contentElement);
        }
        if (text.empty())
        {
            text = winrt::AutomationProperties::GetName(item);
        }
        // Without a name of its own, the item makes one from its content, which would bring a collapsed text back.
        if (text.empty() && contentElement.Visibility() == winrt::Visibility::Visible)
        {
            if (auto const peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(item))
            {
                text = peer.GetName();
            }
        }
        standIn.Content(box_value(text));
    }
    else
    {
        standIn.Content(content);
        standIn.ContentTemplate(item.ContentTemplate());
        standIn.ContentTemplateSelector(item.ContentTemplateSelector());
    }

    standIn.IsEnabled(item.IsEnabled());
    standIn.Visibility(item.Visibility());
    winrt::AutomationProperties::SetName(standIn, winrt::AutomationProperties::GetName(item));

    return standIn;
}

winrt::UIElement BreadcrumbElementFactory::GetElementCore(const winrt::ElementFactoryGetArgs& args)
{
    if (auto const element = args.Data().try_as<winrt::FrameworkElement>())
    {
        // The item that has the element: the element itself, or an item that shows it as its content.
        auto const ownItem = element.try_as<winrt::BreadcrumbBarItem>();
        auto const item = ownItem ? ownItem : element.Parent().try_as<winrt::BreadcrumbBarItem>();
        if (item && winrt::VisualTreeHelper::GetParent(item))
        {
            // An element can only be in one place, and the bar keeps the items that the ellipsis drop-down lists.
            return CreateStandIn(element, item);
        }

        if (ownItem)
        {
            return ownItem;
        }
    }

    auto const newContent = [itemTemplateWrapper = m_itemTemplateWrapper, args]()
    {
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
        winrt::get_self<BreadcrumbBarItem>(breadcrumbItem)->m_isContentSetByFactory = true;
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
            if (breadcrumbItemImpl->m_representedElement)
            {
                // A stand-in is used only once. The pool of the item template must not get it.
                return;
            }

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
            else if (auto const contentElement = breadcrumbItem.Content().try_as<winrt::FrameworkElement>())
            {
                // Setting a value ends a binding that the app has on Content, or writes to its source if it's two-way.
                // Clearing the value takes the binding off without writing, and it's set again below.
                auto const expression = breadcrumbItem.GetBindingExpression(winrt::ContentControl::ContentProperty());
                auto const binding = expression ? expression.ParentBinding() : nullptr;
                if (binding)
                {
                    breadcrumbItem.ClearValue(winrt::ContentControl::ContentProperty());
                }

                // Take the element out, so that it's free for the next item that gets it.
                breadcrumbItem.Content(nullptr);
                if (!breadcrumbItemImpl->m_isContentSetByFactory)
                {
                    // An item of the app keeps its content. It can come back as the last item, which shows its content
                    // in another part than the others, so the part that had the element must not hold on to it.
                    breadcrumbItem.Content(contentElement);
                    if (binding)
                    {
                        breadcrumbItem.SetBinding(winrt::ContentControl::ContentProperty(), binding);
                    }
                }
            }
        }

        if (m_itemTemplateWrapper && isEllipsisDropDownItem)
        {
            m_itemTemplateWrapper.RecycleElement(args);
        }
    }
}
