// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

// Small helpers shared by the items/scrolling coverage tests (FlipView, ListView headers, item peers,
// item chrome, CarouselPanel and ModernCollectionBasePanel). Include after pch.h.

#include <TestEvent.h>
#include <SafeEventRegistration.h>

#define ITEMS_COVERAGE_XMLNS L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace ItemsCoverage
{
    using namespace Microsoft::UI::Xaml::Tests::Common;

    // Loads the markup, optionally prepares it, makes it the window content and waits (bounded) for Loaded and idle.
    // Returns null when the markup failed to load or the root never loaded; callers return early then.
    inline xaml::FrameworkElement^ LoadContent(Platform::String^ markup, const std::function<void(xaml::FrameworkElement^)>& prepare = nullptr)
    {
        xaml::FrameworkElement^ root = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        RunOnUIThread([&]()
        {
            try
            {
                root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(markup));
                if (prepare)
                {
                    // Runs before the content enters the tree (for example to set an ItemsSource first).
                    prepare(root);
                }
                loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                test_infra::TestServices::WindowHelper->WindowContent = root;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                root = nullptr;
            }
        });
        if (!root || !loadedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)))
        {
            VERIFY_FAIL(L"The test content did not load.");
            return nullptr;
        }
        test_infra::TestServices::WindowHelper->WaitForIdle();
        return root;
    }

    inline Platform::Collections::Vector<Platform::Object^>^ MakeStrings(unsigned int count, const wchar_t* prefix = L"i")
    {
        auto items = ref new Platform::Collections::Vector<Platform::Object^>();
        for (unsigned int i = 0; i < count; ++i)
        {
            items->Append(ref new Platform::String((std::wstring(prefix) + std::to_wstring(i)).c_str()));
        }
        return items;
    }

    // Groups for a CollectionViewSource with IsSourceGrouped=True: each group is a vector of strings.
    inline Platform::Collections::Vector<Platform::Object^>^ MakeGroups(std::initializer_list<std::initializer_list<const wchar_t*>> content)
    {
        auto groups = ref new Platform::Collections::Vector<Platform::Object^>();
        for (const auto& items : content)
        {
            auto group = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto item : items)
            {
                group->Append(ref new Platform::String(item));
            }
            groups->Append(group);
        }
        return groups;
    }

    // Must run on the UI thread. True when the object is the CollectionViewGroup of the given source group.
    inline bool IsGroupOf(Platform::Object^ object, Platform::Object^ sourceGroup)
    {
        auto group = dynamic_cast<xaml_data::ICollectionViewGroup^>(object);
        if (!group || !group->Group || !sourceGroup)
        {
            return false;
        }
        Microsoft::WRL::ComPtr<IUnknown> first;
        Microsoft::WRL::ComPtr<IUnknown> second;
        return SUCCEEDED(reinterpret_cast<IUnknown*>(group->Group)->QueryInterface(IID_PPV_ARGS(&first)))
            && SUCCEEDED(reinterpret_cast<IUnknown*>(sourceGroup)->QueryInterface(IID_PPV_ARGS(&second)))
            && first.Get() == second.Get();
    }

    // Must run on the UI thread. Every IID reported by IInspectable::GetIids must be queryable.
    inline void VerifyIidsAreQueryable(IInspectable* inspectable)
    {
        ULONG count = 0;
        IID* rawIids = nullptr;
        const HRESULT hr = inspectable->GetIids(&count, &rawIids);
        wil::unique_cotaskmem_ptr<IID> iids(rawIids);
        VERIFY_SUCCEEDED(hr);
        VERIFY_IS_GREATER_THAN(count, static_cast<ULONG>(0));
        for (ULONG i = 0; i < count; ++i)
        {
            Microsoft::WRL::ComPtr<IUnknown> queried;
            VERIFY_SUCCEEDED(inspectable->QueryInterface(iids.get()[i], reinterpret_cast<void**>(queried.GetAddressOf())));
        }
    }

    inline void VerifyIidsAreQueryable(Platform::Object^ object)
    {
        VerifyIidsAreQueryable(reinterpret_cast<IInspectable*>(object));
    }

    // Must run on the UI thread. The object reports the given runtime class name, and that class's activation factory
    // answers QueryInterface for every IID it reports.
    inline void VerifyRuntimeClassAndFactory(Platform::Object^ object, const wchar_t* runtimeClassName)
    {
        wil::unique_hstring name;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetRuntimeClassName(name.put()));
        VERIFY_ARE_EQUAL(std::wstring(runtimeClassName), std::wstring(WindowsGetStringRawBuffer(name.get(), nullptr)));

        Microsoft::WRL::ComPtr<IActivationFactory> factory;
        VERIFY_SUCCEEDED(RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(runtimeClassName).Get(), IID_PPV_ARGS(&factory)));
        if (factory)
        {
            VerifyIidsAreQueryable(factory.Get());
        }
    }

    // Must run on the UI thread. Name of the current state of a VisualStateGroup in the control's template, or "".
    inline std::wstring CurrentState(xaml_controls::Control^ control, Platform::String^ groupName)
    {
        if (xaml_media::VisualTreeHelper::GetChildrenCount(control) == 0)
        {
            return L"";
        }
        auto templateRoot = dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(control, 0));
        if (!templateRoot)
        {
            return L"";
        }
        for (xaml::VisualStateGroup^ group : xaml::VisualStateManager::GetVisualStateGroups(templateRoot))
        {
            if (group->Name == groupName)
            {
                return group->CurrentState ? std::wstring(group->CurrentState->Name->Data()) : std::wstring();
            }
        }
        return L"";
    }

    // Must run on the UI thread. Text of a boxed string item, or "" for anything else.
    inline std::wstring Text(Platform::Object^ item)
    {
        auto text = dynamic_cast<Platform::String^>(item);
        return text ? std::wstring(text->Data()) : std::wstring();
    }

    // Must run on the UI thread. Position of the element's origin in the coordinate space of 'relativeTo'.
    inline wf::Point Origin(xaml::UIElement^ element, xaml::UIElement^ relativeTo)
    {
        return element->TransformToVisual(relativeTo)->TransformPoint(wf::Point(0, 0));
    }
}
