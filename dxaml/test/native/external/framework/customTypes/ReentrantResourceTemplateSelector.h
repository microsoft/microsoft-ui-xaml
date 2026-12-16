// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <collection.h>

namespace Tests { namespace Native { namespace External { namespace Framework {

    [::Windows::Foundation::Metadata::WebHostHidden]
    [Microsoft::UI::Xaml::Data::Bindable]
    public ref class ReentrantContentItem sealed
    {
    public:
        property Microsoft::UI::Xaml::Controls::DataTemplateSelector^ SelectedBy;
    };

    [::Windows::Foundation::Metadata::WebHostHidden]
    [Microsoft::UI::Xaml::Data::Bindable]
    public ref class ReentrantLeafItem sealed
    {
    public:
        property Microsoft::UI::Xaml::Controls::DataTemplateSelector^ SelectedBy;
    };

    [::Windows::Foundation::Metadata::WebHostHidden]
    [Microsoft::UI::Xaml::Data::Bindable]
    public ref class ReentrantSectionItem sealed
    {
    };

    [::Windows::Foundation::Metadata::WebHostHidden]
    [Microsoft::UI::Xaml::Data::Bindable]
    public ref class ReentrantTemplateEntry sealed
    {
    public:
        property ::Windows::UI::Xaml::Interop::TypeName Type;
        property Microsoft::UI::Xaml::DataTemplate^ ItemTemplate;
    };

    [::Windows::Foundation::Metadata::WebHostHidden]
    [Microsoft::UI::Xaml::Markup::ContentProperty(Name = "Templates")]
    [Microsoft::UI::Xaml::Data::Bindable]
    public ref class ReentrantResourceTemplateSelector sealed : public Microsoft::UI::Xaml::Controls::DataTemplateSelector
    {
    public:
        ReentrantResourceTemplateSelector()
        {
            Templates = ref new Platform::Collections::Vector<ReentrantTemplateEntry^>();
        }

        property ::Windows::Foundation::Collections::IVector<ReentrantTemplateEntry^>^ Templates;

    protected:
        virtual Microsoft::UI::Xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item) override
        {
            // The parser can set the selector before Content, which selects for a null item.
            if (item == nullptr)
            {
                return nullptr;
            }
            if (auto content = dynamic_cast<ReentrantContentItem^>(item))
            {
                content->SelectedBy = this;
            }
            if (auto leaf = dynamic_cast<ReentrantLeafItem^>(item))
            {
                leaf->SelectedBy = this;
            }

            for (auto entry : Templates)
            {
                if (entry->Type.Name == item->GetType()->FullName)
                {
                    return entry->ItemTemplate;
                }
            }
            return nullptr;
        }

        virtual Microsoft::UI::Xaml::DataTemplate^ SelectTemplateCore(
            Platform::Object^ item, Microsoft::UI::Xaml::DependencyObject^ container) override
        {
            return SelectTemplateCore(item);
        }
    };

    // Mirrors the selector from the issue 12780 repro: a single template property that the
    // template itself refers back to through the selector's resource key.
    [::Windows::Foundation::Metadata::WebHostHidden]
    [Microsoft::UI::Xaml::Data::Bindable]
    public ref class ReentrantGroupTemplateSelector sealed : public Microsoft::UI::Xaml::Controls::DataTemplateSelector
    {
    public:
        property Microsoft::UI::Xaml::DataTemplate^ Group;

    protected:
        virtual Microsoft::UI::Xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item) override
        {
            return Group;
        }

        virtual Microsoft::UI::Xaml::DataTemplate^ SelectTemplateCore(
            Platform::Object^ item, Microsoft::UI::Xaml::DependencyObject^ container) override
        {
            return Group;
        }
    };
} } } }
