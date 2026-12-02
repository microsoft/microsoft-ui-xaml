// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RangeBaseSubclassIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace RangeBaseSubclassTestTypes {

    namespace uia_provider = Microsoft::UI::Xaml::Automation::Provider;

    // A RangeBase subclass that keeps the base OnCreateAutomationPeer implementation.
    ref class TestRangeBase sealed : public xaml_primitives::RangeBase
    {
    public:
        TestRangeBase() {}
    };

    // Records the ValueChanged notifications raised by a RangeBase.
    struct ValueChangedLog
    {
        std::vector<std::pair<double, double>> changes;
        xaml_primitives::RangeBaseValueChangedEventArgs^ lastArgs;
    };

    const HRESULT c_uiaElementNotEnabled = static_cast<HRESULT>(0x80040200); // UIA_E_ELEMENTNOTENABLED

    // Runs the action and returns the HRESULT of the Platform::Exception it throws, or S_OK.
    template <typename TAction>
    HRESULT CaptureHResult(TAction&& action)
    {
        try
        {
            action();
        }
        catch (Platform::Exception^ e)
        {
            return e->HResult;
        }
        return S_OK;
    }

    Platform::String^ GetRuntimeClassName(Platform::Object^ object)
    {
        Microsoft::WRL::Wrappers::HString name;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetRuntimeClassName(name.GetAddressOf()));
        return ref new Platform::String(name.GetRawBuffer(nullptr));
    }

    // Returns the IIDs reported by IInspectable::GetIids and verifies the object implements each of them.
    std::vector<GUID> GetVerifiedIids(Platform::Object^ object)
    {
        auto inspectable = reinterpret_cast<IInspectable*>(object);
        ULONG count = 0;
        IID* iids = nullptr;
        VERIFY_SUCCEEDED(inspectable->GetIids(&count, &iids));
        auto freeIids = wil::scope_exit([iids]() { ::CoTaskMemFree(iids); });

        std::vector<GUID> result(iids, iids + count);
        for (const auto& iid : result)
        {
            Microsoft::WRL::ComPtr<IUnknown> unknown;
            VERIFY_SUCCEEDED(inspectable->QueryInterface(iid, reinterpret_cast<void**>(unknown.GetAddressOf())));
        }
        return result;
    }

    bool ContainsIid(const std::vector<GUID>& iids, const GUID& iid)
    {
        return std::find(iids.begin(), iids.end(), iid) != iids.end();
    }

    // Creates a TestRangeBase (Minimum 0, Maximum 10, Value 4, SmallChange 1, LargeChange 3) that records its
    // ValueChanged notifications, and shows it inside a Grid. Call on the UI thread.
    TestRangeBase^ CreateRangeBaseInWindow(const std::shared_ptr<ValueChangedLog>& log)
    {
        auto rangeBase = ref new TestRangeBase();
        rangeBase->Width = 100;
        rangeBase->Height = 20;
        rangeBase->Maximum = 10;
        rangeBase->Minimum = 0;
        rangeBase->Value = 4;
        rangeBase->SmallChange = 1;
        rangeBase->LargeChange = 3;
        rangeBase->ValueChanged += ref new xaml_primitives::RangeBaseValueChangedEventHandler(
            [log](Platform::Object^, xaml_primitives::RangeBaseValueChangedEventArgs^ args)
        {
            log->changes.emplace_back(args->OldValue, args->NewValue);
            log->lastArgs = args;
        });

        auto root = ref new xaml_controls::Grid();
        root->Children->Append(rangeBase);
        TestServices::WindowHelper->WindowContent = root;
        return rangeBase;
    }

    void VerifyValueChange(const std::shared_ptr<ValueChangedLog>& log, size_t index, double oldValue, double newValue)
    {
        VERIFY_IS_LESS_THAN(index, log->changes.size());
        if (index < log->changes.size())
        {
            VERIFY_ARE_EQUAL(oldValue, log->changes[index].first);
            VERIFY_ARE_EQUAL(newValue, log->changes[index].second);
        }
    }

} // namespace RangeBaseSubclassTestTypes

using namespace RangeBaseSubclassTestTypes;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Slider {

    bool RangeBaseSubclassIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RangeBaseSubclassIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RangeBaseSubclassIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RangeBaseSubclassIntegrationTests::CustomRangeBaseCreatesRangeBaseAutomationPeer()
    {
        TestCleanupWrapper cleanup;

        auto log = std::make_shared<ValueChangedLog>();
        TestRangeBase^ rangeBase = nullptr;
        uia_provider::IRangeValueProvider^ provider = nullptr;

        RunOnUIThread([&]()
        {
            rangeBase = CreateRangeBaseInWindow(log);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(rangeBase);
            VERIFY_IS_NOT_NULL(peer);
            if (!peer)
            {
                return;
            }

            LOG_OUTPUT(L"The base RangeBase implementation creates a RangeBaseAutomationPeer owned by the RangeBase.");
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Microsoft.UI.Xaml.Automation.Peers.RangeBaseAutomationPeer"), GetRuntimeClassName(peer));
            auto rangeBasePeer = dynamic_cast<xaml_automation_peers::RangeBaseAutomationPeer^>(peer);
            VERIFY_IS_NOT_NULL(rangeBasePeer);
            if (rangeBasePeer)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(rangeBase, rangeBasePeer->Owner));
            }
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(rangeBase)));

            LOG_OUTPUT(L"The peer supports the RangeValue pattern only.");
            VERIFY_IS_NULL(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            provider = dynamic_cast<uia_provider::IRangeValueProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::RangeValue));
            VERIFY_IS_NOT_NULL(provider);
            if (!provider)
            {
                return;
            }

            VERIFY_ARE_EQUAL(0.0, provider->Minimum);
            VERIFY_ARE_EQUAL(10.0, provider->Maximum);
            VERIFY_ARE_EQUAL(4.0, provider->Value);
            VERIFY_ARE_EQUAL(1.0, provider->SmallChange);
            VERIFY_ARE_EQUAL(3.0, provider->LargeChange);
            VERIFY_IS_FALSE(provider->IsReadOnly);

            LOG_OUTPUT(L"The provider reflects later property changes.");
            rangeBase->Maximum = 20;
            rangeBase->SmallChange = 2;
            VERIFY_ARE_EQUAL(20.0, provider->Maximum);
            VERIFY_ARE_EQUAL(2.0, provider->SmallChange);

            LOG_OUTPUT(L"SetValue through the provider updates RangeBase.Value.");
            provider->SetValue(6);
            VERIFY_ARE_EQUAL(6.0, rangeBase->Value);
            VERIFY_ARE_EQUAL(6.0, provider->Value);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"ValueChanged was raised once with OldValue 4 and NewValue 6.");
            VERIFY_ARE_EQUAL(1u, log->changes.size());
            VerifyValueChange(log, 0, 4.0, 6.0);
            log->lastArgs = nullptr;
        });
    }

    void RangeBaseSubclassIntegrationTests::RangeBaseRejectsInvalidValuesThroughPropertiesAndPeer()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        auto log = std::make_shared<ValueChangedLog>();
        TestRangeBase^ rangeBase = nullptr;

        RunOnUIThread([&]()
        {
            rangeBase = CreateRangeBaseInWindow(log);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            struct PropertyCase
            {
                const wchar_t* name;
                std::function<void(TestRangeBase^, double)> set;
                std::function<double(TestRangeBase^)> get;
            };
            const PropertyCase properties[] =
            {
                { L"Value", [](TestRangeBase^ r, double v) { r->Value = v; }, [](TestRangeBase^ r) { return r->Value; } },
                { L"Minimum", [](TestRangeBase^ r, double v) { r->Minimum = v; }, [](TestRangeBase^ r) { return r->Minimum; } },
                { L"Maximum", [](TestRangeBase^ r, double v) { r->Maximum = v; }, [](TestRangeBase^ r) { return r->Maximum; } },
                { L"SmallChange", [](TestRangeBase^ r, double v) { r->SmallChange = v; }, [](TestRangeBase^ r) { return r->SmallChange; } },
                { L"LargeChange", [](TestRangeBase^ r, double v) { r->LargeChange = v; }, [](TestRangeBase^ r) { return r->LargeChange; } },
            };
            const double invalidValues[] =
            {
                std::numeric_limits<double>::quiet_NaN(),
                std::numeric_limits<double>::infinity(),
                -std::numeric_limits<double>::infinity(),
            };

            for (const auto& property : properties)
            {
                const double before = property.get(rangeBase);
                for (const double invalidValue : invalidValues)
                {
                    LOG_OUTPUT(L"Setting %s to %f fails with E_INVALIDARG and keeps %f.", property.name, invalidValue, before);
                    VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { property.set(rangeBase, invalidValue); }));
                    VERIFY_ARE_EQUAL(before, property.get(rangeBase));
                }
            }

            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(rangeBase);
            VERIFY_IS_NOT_NULL(peer);
            auto provider = peer ? dynamic_cast<uia_provider::IRangeValueProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::RangeValue)) : nullptr;
            VERIFY_IS_NOT_NULL(provider);
            if (!provider)
            {
                return;
            }

            LOG_OUTPUT(L"The provider rejects values outside [Minimum, Maximum] and NaN.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { provider->SetValue(10.5); }));
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { provider->SetValue(-0.5); }));
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { provider->SetValue(std::numeric_limits<double>::quiet_NaN()); }));
            VERIFY_ARE_EQUAL(4.0, rangeBase->Value);

            LOG_OUTPUT(L"The provider accepts both ends of the range.");
            provider->SetValue(10);
            VERIFY_ARE_EQUAL(10.0, rangeBase->Value);
            provider->SetValue(0);
            VERIFY_ARE_EQUAL(0.0, rangeBase->Value);
            provider->SetValue(4);
            VERIFY_ARE_EQUAL(4.0, rangeBase->Value);

            LOG_OUTPUT(L"A disabled control is read-only and rejects SetValue with UIA_E_ELEMENTNOTENABLED, before the range check.");
            rangeBase->IsEnabled = false;
            VERIFY_IS_TRUE(provider->IsReadOnly);
            VERIFY_ARE_EQUAL(c_uiaElementNotEnabled, CaptureHResult([&]() { provider->SetValue(5); }));
            VERIFY_ARE_EQUAL(c_uiaElementNotEnabled, CaptureHResult([&]() { provider->SetValue(11); }));
            VERIFY_ARE_EQUAL(4.0, rangeBase->Value);

            LOG_OUTPUT(L"After the control is enabled again, SetValue works.");
            rangeBase->IsEnabled = true;
            VERIFY_IS_FALSE(provider->IsReadOnly);
            provider->SetValue(5);
            VERIFY_ARE_EQUAL(5.0, rangeBase->Value);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Only the accepted changes raised ValueChanged.");
            VERIFY_ARE_EQUAL(4u, log->changes.size());
            VerifyValueChange(log, 0, 4.0, 10.0);
            VerifyValueChange(log, 1, 10.0, 0.0);
            VerifyValueChange(log, 2, 0.0, 4.0);
            VerifyValueChange(log, 3, 4.0, 5.0);
            log->lastArgs = nullptr;
        });
    }

    void RangeBaseSubclassIntegrationTests::RangeBaseTypesListTheirInterfacesFromGetIids()
    {
        TestCleanupWrapper cleanup;

        auto log = std::make_shared<ValueChangedLog>();
        TestRangeBase^ rangeBase = nullptr;

        RunOnUIThread([&]()
        {
            rangeBase = CreateRangeBaseInWindow(log);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A Slider reports its public RangeBase, Control and element interfaces.");
            auto slider = ref new xaml_controls::Slider();
            VERIFY_ARE_EQUAL(ref new Platform::String(L"Microsoft.UI.Xaml.Controls.Slider"), GetRuntimeClassName(slider));
            auto sliderIids = GetVerifiedIids(slider);
            VERIFY_IS_TRUE(ContainsIid(sliderIids, __uuidof(xaml_controls::ISlider^)));
            VERIFY_IS_TRUE(ContainsIid(sliderIids, __uuidof(xaml_primitives::IRangeBase^)));
            VERIFY_IS_TRUE(ContainsIid(sliderIids, __uuidof(xaml_controls::IControl^)));
            VERIFY_IS_TRUE(ContainsIid(sliderIids, __uuidof(xaml::IFrameworkElement^)));
            VERIFY_IS_TRUE(ContainsIid(sliderIids, __uuidof(xaml::IUIElement^)));
            VERIFY_IS_TRUE(ContainsIid(sliderIids, __uuidof(xaml::IDependencyObject^)));

            LOG_OUTPUT(L"The RangeBaseAutomationPeer of a custom RangeBase reports its public peer and provider interfaces.");
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(rangeBase);
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                VERIFY_ARE_EQUAL(ref new Platform::String(L"Microsoft.UI.Xaml.Automation.Peers.RangeBaseAutomationPeer"), GetRuntimeClassName(peer));
                auto peerIids = GetVerifiedIids(peer);
                VERIFY_IS_TRUE(ContainsIid(peerIids, __uuidof(xaml_automation_peers::IRangeBaseAutomationPeer^)));
                VERIFY_IS_TRUE(ContainsIid(peerIids, __uuidof(uia_provider::IRangeValueProvider^)));
                VERIFY_IS_TRUE(ContainsIid(peerIids, __uuidof(xaml_automation_peers::IFrameworkElementAutomationPeer^)));
                VERIFY_IS_TRUE(ContainsIid(peerIids, __uuidof(xaml_automation_peers::IAutomationPeer^)));
                VERIFY_IS_TRUE(ContainsIid(peerIids, __uuidof(xaml::IDependencyObject^)));
            }

            rangeBase->Value = 7;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The ValueChanged event args report their public interfaces and runtime class name.");
            VERIFY_ARE_EQUAL(1u, log->changes.size());
            auto args = log->lastArgs;
            VERIFY_IS_NOT_NULL(args);
            if (args)
            {
                VERIFY_ARE_EQUAL(4.0, args->OldValue);
                VERIFY_ARE_EQUAL(7.0, args->NewValue);
                VERIFY_ARE_EQUAL(ref new Platform::String(L"Microsoft.UI.Xaml.Controls.Primitives.RangeBaseValueChangedEventArgs"), GetRuntimeClassName(args));
                auto argsIids = GetVerifiedIids(args);
                VERIFY_IS_TRUE(ContainsIid(argsIids, __uuidof(xaml_primitives::IRangeBaseValueChangedEventArgs^)));
                VERIFY_IS_TRUE(ContainsIid(argsIids, __uuidof(xaml::IRoutedEventArgs^)));
            }
            log->lastArgs = nullptr;
        });
    }

} } } } } }
