// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "NavigationViewItemsFactory.h"
#include "NavigationViewItemBase.h"
#include "NavigationViewItem.h"
#include "ItemTemplateWrapper.h"
#include "ItemsRepeater.h"
#include "ItemsRepeater.common.h"
#include "RecyclePool.h"

void NavigationViewItemsFactory::UserElementFactory(winrt::IInspectable const& newValue)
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

    navigationViewItemPool = std::vector<winrt::NavigationViewItem>();
}

// Retrieve the element that will be displayed for a specific data item.
// If the resolved element is not derived from NavigationViewItemBase, wrap in a NavigationViewItem before returning.
winrt::UIElement NavigationViewItemsFactory::GetElementCore(winrt::ElementFactoryGetArgs const& args)
{
    auto const newContent = [itemTemplateWrapper = m_itemTemplateWrapper, args]() {
        // The app's own items, and SettingsItem, are their own containers and are not templated.
        if (auto const appItem = args.Data().try_as<winrt::NavigationViewItemBase>())
        {
            winrt::get_self<NavigationViewItemBase>(appItem)->MarkAsAppItem();
            return args.Data();
        }

        if (itemTemplateWrapper)
        {
            return itemTemplateWrapper.GetElement(args).as<winrt::IInspectable>();
        }
        return args.Data();
    }();

    // Element is already of expected type, just return it
    if (auto const newItem = newContent.try_as<winrt::NavigationViewItemBase>())
    {
        // When reusing a recycled data-bound container from the pool that has neither a classic {Binding}
        // nor compiled {x:Bind} (where IDataTemplateComponent::Recycle only releases source listeners and
        // leaves target-to-source TwoWay callbacks pointing at the previous dataRoot until ProcessBindings),
        // clear stale IsSelected before ViewManager prepares the container for the new data item.
        if (newItem != args.Data() &&
            ItemsRepeater::TryGetVirtualizationInfo(newItem) &&
            !newItem.GetBindingExpression(winrt::NavigationViewItemBase::IsSelectedProperty()) &&
            !CachedVisualTreeHelpers::GetDataTemplateComponent(newItem))
        {
            if (newItem.IsSelected())
            {
                newItem.IsSelected(false);
            }
        }
        // The compiled {x:Bind} containers skipped above are reset in NavigationView::OnRepeaterElementPrepared, or after the last
        // x:Phase, unless a binding sets IsSelected for the new item before that.
        winrt::get_self<NavigationViewItemBase>(newItem)->IsSelectedSetForCurrentItem(false);
        return newItem;
    }

    // Get or create a wrapping container for the data
    auto const nvi = [this]() {
        while (navigationViewItemPool.size() > 0)
        {
            auto nvi = navigationViewItemPool.back();
            navigationViewItemPool.pop_back();
            // The app may have taken this container as its own item since it was pooled, also in another NavigationView.
            if (winrt::get_self<NavigationViewItem>(nvi)->IsAppItem())
            {
                continue;
            }
            if (nvi.IsSelected())
            {
                nvi.IsSelected(false);
            }
            return nvi;
        }
        return winrt::make<NavigationViewItem>();
    }();
    auto const nviImpl = winrt::get_self<NavigationViewItem>(nvi);
    nviImpl->CreatedByNavigationViewItemsFactory(true);
    nviImpl->IsSelectedSetForCurrentItem(false);

    // If a user provided item template exists, just pass the template and data down to the ContentPresenter of the NavigationViewItem
    if (m_itemTemplateWrapper)
    {
        if (auto itemTemplateWrapper = TryGetItemTemplateWrapper(m_itemTemplateWrapper))
        {
            // Recycle newContent
            auto const tempArgs = winrt::ElementFactoryRecycleArgs();
            tempArgs.Element(newContent.try_as<winrt::UIElement>());
            m_itemTemplateWrapper.RecycleElement(tempArgs);


            nviImpl->Content(args.Data());
            nviImpl->ContentTemplate(itemTemplateWrapper->Template());
            nviImpl->ContentTemplateSelector(itemTemplateWrapper->TemplateSelector());
            return *nviImpl;
        }
    }

    nviImpl->Content(newContent);
    return *nviImpl;
}

void NavigationViewItemsFactory::RecycleElementCore(winrt::ElementFactoryRecycleArgs const& args)
{
    if (auto element = args.Element())
    {
        if (auto nvi = element.try_as<winrt::NavigationViewItem>())
        {
            auto const nviImpl = winrt::get_self<NavigationViewItem>(nvi);
            // Check whether we wrapped the element in a NavigationViewItem ourselves.
            // If yes, we are responsible for recycling it.
            if (nviImpl->CreatedByNavigationViewItemsFactory())
            {
                nviImpl->CreatedByNavigationViewItemsFactory(false);
                UnlinkElementFromParent(args);
                args.Element(nullptr);

                // Retain the NVI that we created for future re-use
                navigationViewItemPool.push_back(nvi);

                // Retrieve the proper element that requires recycling for a user defined item template
                // and update the args correspondingly
                if (m_itemTemplateWrapper)
                {
                    // TODO: Retrieve the element and add to the args
                }
            }
        }

        UnlinkElementFromParent(args);

        // Only give the template back what it made and the app didn't take over. The app's own items and SettingsItem
        // would otherwise be handed out again for other data. args.Element() is null when we kept our own wrapper above.
        auto const item = args.Element().try_as<winrt::NavigationViewItemBase>();
        const bool isAppItem = item && winrt::get_self<NavigationViewItemBase>(item)->IsAppItem();
        if (m_itemTemplateWrapper && args.Element() && !isAppItem && RecyclePool::GetOriginTemplate(args.Element()))
        {
            m_itemTemplateWrapper.RecycleElement(args);
        }
    }
}

void NavigationViewItemsFactory::UnlinkElementFromParent(winrt::ElementFactoryRecycleArgs const& args)
{
    // We want to unlink the containers from the parent repeater
    // in case we are required to move it to a different repeater.
    if (auto panel = args.Parent().try_as<winrt::Panel>())
    {
        auto children = panel.Children();
        unsigned int childIndex = 0;
        if (children.IndexOf(args.Element(), childIndex))
        {
            children.RemoveAt(childIndex);
            args.Parent(nullptr);
        }
    }
}
