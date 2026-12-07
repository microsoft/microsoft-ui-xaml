// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "NavigationTransitionInfoCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace NavigationTransitionInfoCoverageIntegrationTestsTypes {

    // A NavigationTransitionInfo subclass whose overrides record their calls and always call the base implementation.
    ref class NtiCovRecordingTransitionInfo sealed : public xaml_animation::NavigationTransitionInfo
    {
    public:
        NtiCovRecordingTransitionInfo()
            : m_getCount(0)
            , m_setCount(0)
            , m_baseSetReturnedCount(0)
            , m_lastBaseGetWasEmpty(false)
        {
        }

    internal:
        void SetStateToReport(Platform::String^ state) { m_stateToReport = state; }
        Platform::String^ CallGetNavigationStateCore() { return GetNavigationStateCore(); }
        void CallSetNavigationStateCore(Platform::String^ state) { SetNavigationStateCore(state); }

        int GetCallCount() { return m_getCount; }
        int SetCallCount() { return m_setCount; }
        int BaseSetReturnedCount() { return m_baseSetReturnedCount; }
        bool LastBaseGetWasEmpty() { return m_lastBaseGetWasEmpty; }
        Platform::String^ LastSetState() { return m_lastSetState; }

    protected:
        virtual Platform::String^ GetNavigationStateCore() override
        {
            ++m_getCount;
            auto baseState = xaml_animation::NavigationTransitionInfo::GetNavigationStateCore();
            m_lastBaseGetWasEmpty = (baseState == nullptr || baseState->IsEmpty());
            return m_stateToReport;
        }

        virtual void SetNavigationStateCore(Platform::String^ navigationState) override
        {
            ++m_setCount;
            m_lastSetState = navigationState;
            xaml_animation::NavigationTransitionInfo::SetNavigationStateCore(navigationState);
            ++m_baseSetReturnedCount;
        }

    private:
        Platform::String^ m_stateToReport;
        Platform::String^ m_lastSetState;
        int m_getCount;
        int m_setCount;
        int m_baseSetReturnedCount;
        bool m_lastBaseGetWasEmpty;
    };
}

using namespace ::NavigationTransitionInfoCoverageIntegrationTestsTypes;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Frame {

    namespace
    {
        // Returns the failure code of a product call instead of letting it escape the UI-thread callback.
        template <typename TCall>
        HRESULT TryCall(TCall call)
        {
            try
            {
                call();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Call threw 0x%08x.", e->HResult);
                return e->HResult;
            }
        }
    }

    bool NavigationTransitionInfoCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool NavigationTransitionInfoCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool NavigationTransitionInfoCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void NavigationTransitionInfoCoverageIntegrationTests::DerivedTransitionInfoCallsBaseNavigationStateCore()
    {
        TestCleanupWrapper cleanup;
        // The base SetNavigationStateCore may reject a null state; keep stack printing quiet.
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([&]()
        {
            auto info = ref new NtiCovRecordingTransitionInfo();
            info->SetStateToReport(L"custom-state");

            LOG_OUTPUT(L"GetNavigationStateCore: the override reports its own state; the base has none.");
            Platform::String^ reported = nullptr;
            VERIFY_SUCCEEDED(TryCall([&]() { reported = info->CallGetNavigationStateCore(); }));
            VERIFY_ARE_EQUAL(1, info->GetCallCount());
            VERIFY_IS_NOT_NULL(reported);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"custom-state", reported));
            VERIFY_IS_TRUE(info->LastBaseGetWasEmpty());

            LOG_OUTPUT(L"SetNavigationStateCore with a state: the base accepts it.");
            VERIFY_SUCCEEDED(TryCall([&]() { info->CallSetNavigationStateCore(L"restored-state"); }));
            VERIFY_ARE_EQUAL(1, info->SetCallCount());
            VERIFY_ARE_EQUAL(1, info->BaseSetReturnedCount());
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"restored-state", info->LastSetState()));

            // The base keeps no state: it still reports none after a state was set.
            reported = nullptr;
            VERIFY_SUCCEEDED(TryCall([&]() { reported = info->CallGetNavigationStateCore(); }));
            VERIFY_ARE_EQUAL(2, info->GetCallCount());
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"custom-state", reported));
            VERIFY_IS_TRUE(info->LastBaseGetWasEmpty());

            LOG_OUTPUT(L"SetNavigationStateCore with a null state: the result of the base call is logged, not asserted.");
            const HRESULT nullStateResult = TryCall([&]() { info->CallSetNavigationStateCore(nullptr); });
            LOG_OUTPUT(L"SetNavigationStateCore(null) returned 0x%08x.", static_cast<unsigned int>(nullStateResult));
            VERIFY_ARE_EQUAL(2, info->SetCallCount());
            VERIFY_IS_NULL(info->LastSetState());
            VERIFY_ARE_EQUAL(2, info->GetCallCount());
        });
    }

} } } } } }
