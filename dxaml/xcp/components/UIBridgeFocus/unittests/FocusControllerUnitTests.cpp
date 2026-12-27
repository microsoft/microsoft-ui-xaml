// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "precomp.h"
#include "FocusControllerUnitTests.h"

#include <FocusController.h>
#include <FocusObserver.h>
#include <atomic>

namespace
{
    class FakeFocusNavigationRequest final : public wrl::RuntimeClass<
        wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>,
        xaml_hosting::IXamlSourceFocusNavigationRequest>
    {
    public:
        explicit FakeFocusNavigationRequest(xaml_hosting::XamlSourceFocusNavigationReason reason)
            : m_reason(reason)
        {
        }

        IFACEMETHOD(get_Reason)(_Out_ xaml_hosting::XamlSourceFocusNavigationReason* pValue) override
        {
            *pValue = m_reason;
            return S_OK;
        }

        IFACEMETHOD(get_HintRect)(_Out_ wf::Rect* pValue) override
        {
            *pValue = {};
            return S_OK;
        }

        IFACEMETHOD(get_CorrelationId)(_Out_ GUID* pValue) override
        {
            *pValue = {};
            return S_OK;
        }

    private:
        xaml_hosting::XamlSourceFocusNavigationReason m_reason;
    };

    class TrackingFocusNavigationRequestFactory final : public wrl::RuntimeClass<
        wrl::RuntimeClassFlags<wrl::WinRtClassicComMix>,
        IActivationFactory,
        xaml_hosting::IXamlSourceFocusNavigationRequestFactory>
    {
    public:
        TrackingFocusNavigationRequestFactory(
            std::atomic<int>* liveCount,
            std::atomic<int>* createdCount,
            xaml_hosting::XamlSourceFocusNavigationReason* lastReason)
            : m_liveCount(liveCount)
            , m_createdCount(createdCount)
            , m_lastReason(lastReason)
        {
            ++(*m_liveCount);
            ++(*m_createdCount);
        }

        ~TrackingFocusNavigationRequestFactory() override
        {
            --(*m_liveCount);
        }

        IFACEMETHOD(ActivateInstance)(_Outptr_ IInspectable** ppInstance) override
        {
            *ppInstance = nullptr;
            return E_NOTIMPL;
        }

        IFACEMETHOD(CreateInstance)(
            xaml_hosting::XamlSourceFocusNavigationReason reason,
            _Outptr_ xaml_hosting::IXamlSourceFocusNavigationRequest** ppInstance) override
        {
            *m_lastReason = reason;
            auto request = wrl::Make<FakeFocusNavigationRequest>(reason);
            return request.CopyTo(ppInstance);
        }

        IFACEMETHOD(CreateInstanceWithHintRect)(
            xaml_hosting::XamlSourceFocusNavigationReason reason,
            wf::Rect,
            _Outptr_ xaml_hosting::IXamlSourceFocusNavigationRequest** ppInstance) override
        {
            return CreateInstance(reason, ppInstance);
        }

        IFACEMETHOD(CreateInstanceWithHintRectAndCorrelationId)(
            xaml_hosting::XamlSourceFocusNavigationReason reason,
            wf::Rect,
            GUID,
            _Outptr_ xaml_hosting::IXamlSourceFocusNavigationRequest** ppInstance) override
        {
            return CreateInstance(reason, ppInstance);
        }

    private:
        std::atomic<int>* m_liveCount;
        std::atomic<int>* m_createdCount;
        xaml_hosting::XamlSourceFocusNavigationReason* m_lastReason;
    };

    std::atomic<int> g_liveFactoryCount{ 0 };
    std::atomic<int> g_createdFactoryCount{ 0 };
    xaml_hosting::XamlSourceFocusNavigationReason g_lastCreatedReason =
        xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Programmatic;
    bool g_returnNullFactory = false;

    struct FactoryStateGuard
    {
        FactoryStateGuard()
        {
            g_liveFactoryCount = 0;
            g_createdFactoryCount = 0;
            g_lastCreatedReason = xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Programmatic;
            g_returnNullFactory = false;
        }

        ~FactoryStateGuard()
        {
            g_returnNullFactory = false;
        }
    };
}

HRESULT FocusObserver::ProcessNavigateFocusRequest(
    _In_ xaml_hosting::IXamlSourceFocusNavigationRequest*,
    _Out_ boolean* pHandled)
{
    *pHandled = FALSE;
    return E_NOTIMPL;
}

namespace DirectUI
{
    _Check_return_ IActivationFactory* CreateActivationFactory_XamlSourceFocusNavigationRequest()
    {
        if (g_returnNullFactory)
        {
            return nullptr;
        }
        auto factory = wrl::Make<TrackingFocusNavigationRequestFactory>(
            &g_liveFactoryCount,
            &g_createdFactoryCount,
            &g_lastCreatedReason);
        return static_cast<IActivationFactory*>(factory.Detach());
    }
}

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace UIBridgeFocus {

    void FocusControllerUnitTests::FocusRestoreReleasesActivationFactory()
    {
        FactoryStateGuard guard;
        auto controller = wrl::Make<FocusController>(nullptr);

        constexpr int restoreIterations = 5;
        for (int i = 0; i < restoreIterations; ++i)
        {
            // FireGotFocus creates the Restore request before instantiating NavigationGotFocusEventArgs
            // (which separately returns E_NOINTERFACE for IDesktopWindowXamlSourceGotFocusEventArgs).
            // Verify the factory is invoked for Restore and released as soon as the request-creation scope exits.
            const HRESULT hr = controller->FireGotFocus(nullptr);
            VERIFY_IS_TRUE(hr == S_OK || hr == E_NOINTERFACE);
            VERIFY_ARE_EQUAL(i + 1, g_createdFactoryCount.load());
            VERIFY_ARE_EQUAL(
                xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_Restore,
                g_lastCreatedReason);
            VERIFY_ARE_EQUAL(0, g_liveFactoryCount.load(), L"Activation factory must be released when FireGotFocus exits.");
        }
    }

    void FocusControllerUnitTests::FocusRestoreHandlesNullActivationFactory()
    {
        FactoryStateGuard guard;
        g_returnNullFactory = true;

        auto controller = wrl::Make<FocusController>(nullptr);

        VERIFY_ARE_EQUAL(E_POINTER, controller->FireGotFocus(nullptr));
        VERIFY_ARE_EQUAL(0, g_createdFactoryCount.load());
        VERIFY_ARE_EQUAL(0, g_liveFactoryCount.load());
    }

    void FocusControllerUnitTests::FireGotFocusReusesExplicitRequestWithoutCreatingFactory()
    {
        FactoryStateGuard guard;
        auto controller = wrl::Make<FocusController>(nullptr);

        auto explicitRequest = wrl::Make<FakeFocusNavigationRequest>(
            xaml_hosting::XamlSourceFocusNavigationReason::XamlSourceFocusNavigationReason_First);
        const HRESULT hr = controller->FireGotFocus(explicitRequest.Get());
        VERIFY_IS_TRUE(hr == S_OK || hr == E_NOINTERFACE);

        VERIFY_ARE_EQUAL(0, g_createdFactoryCount.load());
        VERIFY_ARE_EQUAL(0, g_liveFactoryCount.load());
    }

} } } } }
