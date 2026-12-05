// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <XamlTailored.h>
#include <TestEvent.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common {

    // Helpers shared by the popup, menu, AppBarButton, ContentDialog and CommandingContainer coverage tests.
    class PopupsAndMenusTestHelpers
    {
    public:
        // IInspectable::GetIids must report the given public interface, every reported IID must be queryable, and an
        // interface the object does not implement must fail with E_NOINTERFACE. Works for objects that app code cannot
        // activate (automation peers, event args). Must be called on the object's thread.
        static void VerifyReportedIidsAreQueryable(Platform::Object^ object, const GUID& expectedIid)
        {
            auto inspectable = reinterpret_cast<IInspectable*>(object);
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(inspectable->GetIids(&count, &iids));
            auto freeIids = wil::scope_exit([iids]() { CoTaskMemFree(iids); });

            VERIFY_IS_GREATER_THAN(count, 0u);
            VERIFY_IS_TRUE(std::find(iids, iids + count, expectedIid) != iids + count);
            for (ULONG i = 0; i < count; ++i)
            {
                wrl::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(inspectable->QueryInterface(iids[i], reinterpret_cast<void**>(queried.GetAddressOf())));
                VERIFY_IS_NOT_NULL(queried.Get());
            }

            // XAML objects never implement IPersist.
            wrl::ComPtr<IUnknown> notImplemented;
            VERIFY_ARE_EQUAL(E_NOINTERFACE, inspectable->QueryInterface(IID_IPersist, reinterpret_cast<void**>(notImplemented.GetAddressOf())));
        }

        // The runtime class name that the object reports through IInspectable::GetRuntimeClassName.
        static Platform::String^ GetRuntimeClassName(Platform::Object^ object)
        {
            HSTRING name = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetRuntimeClassName(&name));
            auto deleteName = wil::scope_exit([name]() { WindowsDeleteString(name); });
            return ref new Platform::String(WindowsGetStringRawBuffer(name, nullptr));
        }

        // An attached AutomationProperties value set on an automation peer reads back from the peer.
        static void VerifyItemStatusRoundTripsOnPeer(xaml_automation_peers::AutomationPeer^ peer)
        {
            auto status = ref new Platform::String(L"coverage-item-status");
            xaml_automation::AutomationProperties::SetItemStatus(peer, status);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(status, xaml_automation::AutomationProperties::GetItemStatus(peer)));
            peer->ClearValue(xaml_automation::AutomationProperties::ItemStatusProperty);
            VERIFY_IS_TRUE(peer->ReadLocalValue(xaml_automation::AutomationProperties::ItemStatusProperty) == xaml::DependencyProperty::UnsetValue);
        }

        // The element that has focus in the XamlRoot of the given element. Must be called on the UI thread.
        static xaml::DependencyObject^ GetFocusedElement(xaml::UIElement^ elementInXamlRoot)
        {
            return safe_cast<xaml::DependencyObject^>(xaml_input::FocusManager::GetFocusedElement(elementInXamlRoot->XamlRoot));
        }
        static xaml_controls::Border^ CreateBorder(float width, float height, ::Windows::UI::Color color)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            border->Background = ref new xaml_media::SolidColorBrush(color);
            return border;
        }

        // Closes the popups on the UI thread. Never throws (used from scope_exit).
        static void ClosePopupsNoThrow(std::vector<xaml_primitives::Popup^> popups)
        {
            try
            {
                RunOnUIThread([popups]()
                {
                    for (auto popup : popups)
                    {
                        if (popup && popup->IsOpen)
                        {
                            popup->IsOpen = false;
                        }
                    }
                });
                test_infra::TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the popups failed.");
            }
        }

        // Hides the flyout on the UI thread if it is open and waits (bounded) for Closed. Never throws (used from scope_exit).
        static void HideFlyoutNoThrow(xaml_primitives::FlyoutBase^ flyout)
        {
            try
            {
                auto closed = std::make_shared<Event>();
                bool wasOpen = false;
                ::Windows::Foundation::EventRegistrationToken token{};
                RunOnUIThread([&]()
                {
                    if (flyout && flyout->IsOpen)
                    {
                        wasOpen = true;
                        token = flyout->Closed += ref new wf::EventHandler<Platform::Object^>([closed](Platform::Object^, Platform::Object^) { closed->Set(); });
                        flyout->Hide();
                    }
                });
                if (wasOpen)
                {
                    closed->WaitForNoThrow(std::chrono::milliseconds(5000));
                    RunOnUIThread([&]() { flyout->Closed -= token; });
                }
                test_infra::TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: hiding the flyout failed.");
            }
        }
    };

} } } } }
