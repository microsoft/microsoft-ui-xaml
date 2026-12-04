// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <UIAHwndInteropPeerIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>
#include <atomic>
#include <memory>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

namespace HwndInteropMocks
{
    // The contract between XAML and automation peers that host a native window: XAML queries every peer for it, asks it
    // for a provider that answers for the peer's element, and asks it which peer owns a native window that UIA reaches.
    // WebView2AutomationPeer implements it (controls\dev\WebView2\WebView2-Accessibility.md); declared here with the IID
    // that XAML queries.
    MIDL_INTERFACE("865F5B88-6506-4E64-A4C5-4B7723650731")
    IHwndInteropPeer : public IUnknown
    {
    public:
        virtual HRESULT STDMETHODCALLTYPE GetRawElementProviderSimple(_Outptr_opt_ IRawElementProviderSimple** value) = 0;
        virtual HRESULT STDMETHODCALLTYPE IsCorrectPeerForHwnd(HWND hwnd, _Out_ bool* value) = 0;
    };

    const wchar_t c_providerHelpText[] = L"Help text from the interop provider";

    // Calls the test doubles received. Shared by value with the doubles, which UIA and XAML may call on their own threads.
    struct InteropCalls
    {
        std::atomic<HWND> hwnd{ nullptr }; // The native window the peer claims; set once the window exists.
        std::atomic<int> providerRequests{ 0 };
        std::atomic<int> hwndQueries{ 0 };
        std::atomic<int> claimedHwndQueries{ 0 };
        std::atomic<int> providerOptionsRequests{ 0 };
        std::atomic<int> patternRequests{ 0 };
        std::atomic<int> propertyRequests{ 0 };
        std::atomic<int> nameRequests{ 0 };
        std::atomic<int> hostProviderRequests{ 0 };
    };

    // The provider an interop peer hands to XAML. It answers HelpText itself, reports no patterns, leaves every other
    // property to XAML (E_NOTIMPL) and reports the native window as its host.
    class OverrideProvider : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IRawElementProviderSimple>
    {
    public:
        HRESULT RuntimeClassInitialize(std::shared_ptr<InteropCalls> calls)
        {
            m_calls = std::move(calls);
            return S_OK;
        }

        IFACEMETHODIMP get_ProviderOptions(_Out_ ProviderOptions* value) override
        {
            ++m_calls->providerOptionsRequests;
            *value = ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading;
            return S_OK;
        }

        IFACEMETHODIMP GetPatternProvider(PATTERNID, _Outptr_result_maybenull_ IUnknown** value) override
        {
            ++m_calls->patternRequests;
            *value = nullptr;
            return S_OK;
        }

        IFACEMETHODIMP GetPropertyValue(PROPERTYID propertyId, _Out_ VARIANT* value) override
        {
            ++m_calls->propertyRequests;
            ::VariantInit(value);
            if (propertyId == UIA_NamePropertyId)
            {
                ++m_calls->nameRequests;
            }
            if (propertyId == UIA_HelpTextPropertyId)
            {
                value->vt = VT_BSTR;
                value->bstrVal = ::SysAllocString(c_providerHelpText);
                return S_OK;
            }
            return E_NOTIMPL;
        }

        IFACEMETHODIMP get_HostRawElementProvider(_Outptr_result_maybenull_ IRawElementProviderSimple** value) override
        {
            ++m_calls->hostProviderRequests;
            *value = nullptr;
            const HWND hwnd = m_calls->hwnd.load();
            return hwnd ? ::UiaHostProviderFromHwnd(hwnd, value) : S_OK;
        }

    private:
        std::shared_ptr<InteropCalls> m_calls;
    };

    // An app automation peer that implements the interop contract. It is composed over a FrameworkElementAutomationPeer
    // (the XAML object is the inner, this object the outer), so XAML finds the interop interface on the peer.
    class InteropPeer : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::WinRtClassicComMix | wrl::InhibitWeakReference>, IHwndInteropPeer, wrl::ComposableBase<IInspectable>>
    {
        InspectableClass(L"HwndInteropMocks.InteropPeer", BaseTrust);

    public:
        HRESULT RuntimeClassInitialize(xaml::FrameworkElement^ owner, std::shared_ptr<InteropCalls> calls, xaml_automation_peers::AutomationPeer^* instance)
        {
            m_calls = calls;
            try
            {
                THROW_IF_FAILED(wrl::MakeAndInitialize<OverrideProvider>(&m_provider, calls));
                Platform::Object^ factory;
                THROW_IF_FAILED(wf::GetActivationFactory(
                    wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Automation.Peers.FrameworkElementAutomationPeer").Get(),
                    reinterpret_cast<IInspectable**>(&factory)));
                wrl::ComPtr<IInspectable> outerInspectable;
                THROW_IF_FAILED(QueryInterface(IID_PPV_ARGS(&outerInspectable)));
                Platform::Object^ inner;
                auto peer = safe_cast<xaml_automation_peers::IFrameworkElementAutomationPeerFactory^>(factory)->CreateInstanceWithOwner(
                    owner,
                    reinterpret_cast<Platform::Object^>(outerInspectable.Get()),
                    &inner);
                THROW_IF_FAILED(SetComposableBasePointers(reinterpret_cast<IInspectable*>(inner)));
                *instance = peer;
            }
            CATCH_RETURN();
            return S_OK;
        }

        IFACEMETHODIMP GetRawElementProviderSimple(_Outptr_opt_ IRawElementProviderSimple** value) override
        {
            ++m_calls->providerRequests;
            return m_provider.CopyTo(value);
        }

        IFACEMETHODIMP IsCorrectPeerForHwnd(HWND hwnd, _Out_ bool* value) override
        {
            ++m_calls->hwndQueries;
            *value = (hwnd != nullptr && hwnd == m_calls->hwnd.load());
            if (*value)
            {
                ++m_calls->claimedHwndQueries;
            }
            return S_OK;
        }

    private:
        std::shared_ptr<InteropCalls> m_calls;
        wrl::ComPtr<OverrideProvider> m_provider;
    };

    // An element whose automation peer is an interop peer for the given native window.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class InteropPeerHost sealed : public xaml_controls::Button
    {
    internal:
        InteropPeerHost(std::shared_ptr<InteropCalls> calls) : m_calls(std::move(calls)) {}

    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            xaml_automation_peers::AutomationPeer^ peer = nullptr;
            wrl::ComPtr<InteropPeer> outer;
            VERIFY_SUCCEEDED(wrl::MakeAndInitialize<InteropPeer>(&outer, this, m_calls, &peer));
            return peer;
        }

    private:
        std::shared_ptr<InteropCalls> m_calls;
    };
}

namespace
{
    const wchar_t c_hostName[] = L"InteropPeerHost";
    const wchar_t c_childWindowText[] = L"InteropChildWindow";
    const wchar_t c_unclaimedWindowText[] = L"UnclaimedChildWindow";

    // A native child window, created and destroyed on the UI thread.
    struct ChildWindow
    {
        HWND hwnd = nullptr;

        void Create(HWND parent, const wchar_t* text = c_childWindowText)
        {
            RunOnUIThread([&]()
            {
                hwnd = ::CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, 0, 200, 60, 20, parent, nullptr, nullptr, nullptr);
                LOG_OUTPUT(L"Created child window %p under %p.", hwnd, parent);
            });
            VERIFY_IS_NOT_NULL(hwnd);
        }

        void Destroy()
        {
            RunOnUIThread([&]()
            {
                if (hwnd)
                {
                    ::DestroyWindow(hwnd);
                    hwnd = nullptr;
                }
            });
        }
    };

    std::wstring GetCurrentHelpText(IUIAutomationElement* element)
    {
        std::wstring result;
        BSTR text = nullptr;
        if (SUCCEEDED(element->get_CurrentHelpText(&text)) && text != nullptr)
        {
            result.assign(text, ::SysStringLen(text));
            ::SysFreeString(text);
        }
        return result;
    }

    std::vector<int> ReadIntArray(SAFEARRAY* values)
    {
        std::vector<int> result;
        LONG lower = 0;
        LONG upper = -1;
        if (SUCCEEDED(::SafeArrayGetLBound(values, 1, &lower)) && SUCCEEDED(::SafeArrayGetUBound(values, 1, &upper)))
        {
            for (LONG i = lower; i <= upper; ++i)
            {
                int item = 0;
                VERIFY_SUCCEEDED(::SafeArrayGetElement(values, &i, &item));
                result.push_back(item);
            }
        }
        return result;
    }

    HWND GetCurrentWindowHandle(IUIAutomationElement* element)
    {
        UIA_HWND handle = nullptr;
        VERIFY_SUCCEEDED(element->get_CurrentNativeWindowHandle(&handle));
        return reinterpret_cast<HWND>(handle);
    }

    wrl::ComPtr<IUIAutomationElement> FindByName(IUIAutomation* automation, IUIAutomationElement* root, const wchar_t* name)
    {
        VARIANT nameValue;
        ::VariantInit(&nameValue);
        nameValue.vt = VT_BSTR;
        nameValue.bstrVal = ::SysAllocString(name);
        wrl::ComPtr<IUIAutomationCondition> condition;
        VERIFY_SUCCEEDED(automation->CreatePropertyCondition(UIA_NamePropertyId, nameValue, &condition));
        ::VariantClear(&nameValue);
        wrl::ComPtr<IUIAutomationElement> element;
        VERIFY_SUCCEEDED(root->FindFirst(TreeScope_Descendants, condition.Get(), &element));
        return element;
    }

    void LogElement(const wchar_t* label, IUIAutomationElement* element)
    {
        if (!element)
        {
            LOG_OUTPUT(L"%s: <null>", label);
            return;
        }
        CONTROLTYPEID controlType = 0;
        element->get_CurrentControlType(&controlType);
        UIA_HWND handle = nullptr;
        element->get_CurrentNativeWindowHandle(&handle);
        LOG_OUTPUT(L"%s: name \"%s\", automation id \"%s\", help text \"%s\", control type %d, window %p.",
            label, GetCurrentName(element).c_str(), GetCurrentAutomationId(element).c_str(), GetCurrentHelpText(element).c_str(), static_cast<int>(controlType), handle);
    }

    void LogCalls(const HwndInteropMocks::InteropCalls& calls)
    {
        LOG_OUTPUT(L"Interop calls: provider %d, hwnd queries %d (claimed %d), provider options %d, patterns %d, properties %d (name %d), host provider %d.",
            calls.providerRequests.load(), calls.hwndQueries.load(), calls.claimedHwndQueries.load(), calls.providerOptionsRequests.load(),
            calls.patternRequests.load(), calls.propertyRequests.load(), calls.nameRequests.load(), calls.hostProviderRequests.load());
    }

    // Loads a panel with the interop peer host (named c_hostName) and a plain button (AutomationId "PlainButton").
    void LoadInteropScene(const std::shared_ptr<HwndInteropMocks::InteropCalls>& calls)
    {
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto host = ref new HwndInteropMocks::InteropPeerHost(calls);
            host->Width = 120;
            host->Height = 40;
            xaml_automation::AutomationProperties::SetName(host, ref new Platform::String(c_hostName));
            panel->Children->Append(host);

            auto plain = ref new xaml_controls::Button();
            plain->Content = L"Plain";
            xaml_automation::AutomationProperties::SetAutomationId(plain, L"PlainButton");
            panel->Children->Append(plain);

            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    // The native window that hosts the XAML content: the nearest raw-view ancestor of a XAML element that has a window
    // handle. Must be called on the UIA client thread.
    HWND GetXamlContentWindow(IUIAutomation* automation, IUIAutomationElement* xamlElement)
    {
        wrl::ComPtr<IUIAutomationTreeWalker> walker;
        VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
        wrl::ComPtr<IUIAutomationElement> current = xamlElement;
        for (int depth = 0; current && depth < 20; ++depth)
        {
            UIA_HWND handle = nullptr;
            if (SUCCEEDED(current->get_CurrentNativeWindowHandle(&handle)) && handle != nullptr)
            {
                return reinterpret_cast<HWND>(handle);
            }
            wrl::ComPtr<IUIAutomationElement> parent;
            if (FAILED(walker->GetParentElement(current.Get(), &parent)))
            {
                break;
            }
            current = parent;
        }
        return nullptr;
    }

    // Loads the interop scene, makes the UIA client create the peers and returns the window that hosts the XAML content.
    HWND LoadInteropSceneAndGetContentWindow(const std::shared_ptr<HwndInteropMocks::InteropCalls>& calls)
    {
        LoadInteropScene(calls);
        HWND contentWindow = nullptr;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto plain = FindByAutomationId(automation.Get(), host.Get(), L"PlainButton");
            VERIFY_IS_NOT_NULL(plain.Get());
            if (plain)
            {
                contentWindow = GetXamlContentWindow(automation.Get(), plain.Get());
            }
        });
        LOG_OUTPUT(L"XAML content window %p.", contentWindow);
        VERIFY_IS_NOT_NULL(contentWindow);
        return contentWindow;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    bool UIAHwndInteropPeerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool UIAHwndInteropPeerIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool UIAHwndInteropPeerIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void UIAHwndInteropPeerIntegrationTests::VerifyInteropPeerProviderAnswersForTheElement()
    {
        TestCleanupWrapper cleanup;
        auto calls = std::make_shared<HwndInteropMocks::InteropCalls>();
        ChildWindow child;
        auto destroyChild = wil::scope_exit([&]() { child.Destroy(); });

        const HWND contentWindow = LoadInteropSceneAndGetContentWindow(calls);
        LogCalls(*calls);
        if (!contentWindow)
        {
            return;
        }
        // XAML asked the peer for its provider when the UIA client reached the peer's element.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(calls->providerRequests.load(), 1);

        child.Create(contentWindow);
        calls->hwnd = child.hwnd;

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());

            // Only the peer's name comes from XAML (the provider leaves it to XAML with E_NOTIMPL), so the element is
            // found by that name.
            auto element = FindByName(automation.Get(), host.Get(), c_hostName);
            LogElement(L"Interop peer element", element.Get());
            VERIFY_IS_NOT_NULL(element.Get());
            if (!element)
            {
                return;
            }

            // The provider answers the properties it knows.
            VerifyTextEquals(HwndInteropMocks::c_providerHelpText, GetCurrentHelpText(element.Get()));

            // The provider's host is the native window, so UIA reports that window for the element.
            VERIFY_IS_TRUE(GetCurrentWindowHandle(element.Get()) == child.hwnd);

            // The provider answers the patterns: it reports none, although the owner is a Button whose own peer supports
            // Invoke.
            const int patternRequestsBefore = calls->patternRequests.load();
            wrl::ComPtr<IUnknown> invoke;
            VERIFY_SUCCEEDED(element->GetCurrentPattern(UIA_InvokePatternId, &invoke));
            VERIFY_IS_NULL(invoke.Get());
            VERIFY_IS_GREATER_THAN(calls->patternRequests.load(), patternRequestsBefore);
        });
        LogCalls(*calls);
    }

    void UIAHwndInteropPeerIntegrationTests::VerifyChildWindowOfInteropPeerIsResolvedToThePeer()
    {
        TestCleanupWrapper cleanup;
        auto calls = std::make_shared<HwndInteropMocks::InteropCalls>();
        ChildWindow claimed;
        ChildWindow unclaimed;
        auto destroyChildren = wil::scope_exit([&]()
        {
            claimed.Destroy();
            unclaimed.Destroy();
        });

        const HWND contentWindow = LoadInteropSceneAndGetContentWindow(calls);
        if (!contentWindow)
        {
            return;
        }
        claimed.Create(contentWindow, c_childWindowText);
        unclaimed.Create(contentWindow, c_unclaimedWindowText);
        calls->hwnd = claimed.hwnd;
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));

            // Control: a child window of the XAML content that no peer claims keeps its own element. XAML still asks the
            // peers whether they own it.
            wrl::ComPtr<IUIAutomationElement> unclaimedElement;
            VERIFY_SUCCEEDED(automation->ElementFromHandle(reinterpret_cast<UIA_HWND>(unclaimed.hwnd), &unclaimedElement));
            LogElement(L"Element of the unclaimed child window", unclaimedElement.Get());
            LogCalls(*calls);
            VERIFY_IS_NOT_NULL(unclaimedElement.Get());
            if (unclaimedElement)
            {
                VerifyTextEquals(c_unclaimedWindowText, GetCurrentName(unclaimedElement.Get()));
                VERIFY_IS_TRUE(GetCurrentHelpText(unclaimedElement.Get()).empty());
            }
            VERIFY_IS_GREATER_THAN_OR_EQUAL(calls->hwndQueries.load(), 1);
            VERIFY_ARE_EQUAL(0, calls->claimedHwndQueries.load());

            // The claimed child window is resolved to the peer: UIA reports the peer's name and the peer's provider
            // answers for the window's element.
            wrl::ComPtr<IUIAutomationElement> claimedElement;
            VERIFY_SUCCEEDED(automation->ElementFromHandle(reinterpret_cast<UIA_HWND>(claimed.hwnd), &claimedElement));
            LogElement(L"Element of the claimed child window", claimedElement.Get());
            LogCalls(*calls);
            VERIFY_IS_NOT_NULL(claimedElement.Get());
            VERIFY_IS_GREATER_THAN_OR_EQUAL(calls->claimedHwndQueries.load(), 1);
            if (!claimedElement)
            {
                return;
            }
            VerifyTextEquals(c_hostName, GetCurrentName(claimedElement.Get()));
            VerifyTextEquals(HwndInteropMocks::c_providerHelpText, GetCurrentHelpText(claimedElement.Get()));
            VERIFY_IS_TRUE(GetCurrentWindowHandle(claimedElement.Get()) == claimed.hwnd);

            // The element stays under the XAML content.
            wrl::ComPtr<IUIAutomationElement> parent;
            VERIFY_SUCCEEDED(walker->GetParentElement(claimedElement.Get(), &parent));
            LogElement(L"Its raw-view parent", parent.Get());
            VERIFY_IS_NOT_NULL(parent.Get());
            if (parent)
            {
                VERIFY_IS_TRUE(GetCurrentWindowHandle(parent.Get()) == contentWindow);
            }
        });
    }

    void UIAHwndInteropPeerIntegrationTests::VerifyRuntimeIdPropertyOfElementsThroughUia()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto button = ref new xaml_controls::Button();
            button->Content = L"Runtime id";
            xaml_automation::AutomationProperties::SetAutomationId(button, L"RuntimeIdButton");
            TestServices::WindowHelper->WindowContent = button;
        });
        TestServices::WindowHelper->WaitForIdle();

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            auto button = FindByAutomationId(automation.Get(), host.Get(), L"RuntimeIdButton");
            VERIFY_IS_NOT_NULL(button.Get());
            if (!button)
            {
                return;
            }

            wrl::ComPtr<IUIAutomationTreeWalker> walker;
            VERIFY_SUCCEEDED(automation->get_RawViewWalker(&walker));
            wrl::ComPtr<IUIAutomationElement> windowRoot;
            VERIFY_SUCCEEDED(walker->GetParentElement(button.Get(), &windowRoot));
            VERIFY_IS_NOT_NULL(windowRoot.Get());

            // The RuntimeId property read like any other property equals the element's runtime id.
            for (auto element : { button.Get(), windowRoot.Get() })
            {
                if (!element)
                {
                    continue;
                }
                LogElement(L"Element", element);
                SAFEARRAY* runtimeId = nullptr;
                VERIFY_SUCCEEDED(element->GetRuntimeId(&runtimeId));
                VARIANT value;
                ::VariantInit(&value);
                VERIFY_SUCCEEDED(element->GetCurrentPropertyValueEx(UIA_RuntimeIdPropertyId, TRUE, &value));
                LOG_OUTPUT(L"RuntimeId property: vt 0x%04X.", value.vt);
                VERIFY_ARE_EQUAL(static_cast<int>(VT_ARRAY | VT_I4), static_cast<int>(value.vt));
                if (value.vt == (VT_ARRAY | VT_I4) && runtimeId != nullptr)
                {
                    std::vector<int> expected = ReadIntArray(runtimeId);
                    std::vector<int> actual = ReadIntArray(value.parray);
                    VERIFY_IS_FALSE(expected.empty());
                    VERIFY_IS_TRUE(expected == actual);
                }
                ::VariantClear(&value);
                if (runtimeId)
                {
                    ::SafeArrayDestroy(runtimeId);
                }
            }
        });
    }

} } } } } }