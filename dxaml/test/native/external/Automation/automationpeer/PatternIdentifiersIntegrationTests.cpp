// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <PatternIdentifiersIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

namespace
{
    namespace xa = ::Microsoft::UI::Xaml::Automation;
    using PropertyValue = ::Windows::Foundation::PropertyValue;

    // The kind of new value raised for the first property after the XAML restart.
    enum class FirstValue
    {
        Bool,
        Enum, // A boxed XAML enum, reported to UIA as VT_I4.
        Double,
        String,
        None, // Element-array and integer properties: raised with an empty new value. CUIAWindow::CValueToVariant converts
              // Int32 values to VT_INT, which UIA does not deliver for its integer properties; once it produces VT_I4, the
              // integer properties can be raised with Int32 values and their delivery as VT_I4 required.
    };

    struct PatternIdentifiersFactory
    {
        const wchar_t* runtimeClass;
        GUID instanceIid; // I<X>PatternIdentifiers, from the Microsoft.UI.Xaml metadata
        GUID staticsIid;  // I<X>PatternIdentifiersStatics
        // Two different properties of the class, or the same one twice when the class has only one.
        std::function<xa::AutomationProperty^()> firstProperty;
        std::function<xa::AutomationProperty^()> secondProperty;
        // True when the class exposes a single property, so firstProperty and secondProperty are the same identifier.
        bool sameProperty;
        // The documented UIA property of firstProperty and the kind of value raised for it.
        PROPERTYID firstUiaProperty;
        FirstValue firstValue;
    };

    // The boxed enum raised for an enum property, and its UIA value.
    Platform::Object^ MakeRestartEnum(PROPERTYID uiaProperty, int& uiaValue)
    {
        switch (uiaProperty)
        {
        case UIA_DockDockPositionPropertyId: uiaValue = 4; return xa::DockPosition::Fill;
        case UIA_ExpandCollapseExpandCollapseStatePropertyId: uiaValue = 1; return xa::ExpandCollapseState::Expanded;
        case UIA_ToggleToggleStatePropertyId: uiaValue = 1; return xa::ToggleState::On;
        default: uiaValue = -1; return nullptr;
        }
    }

    Platform::Object^ MakeRestartValue(FirstValue kind, PROPERTYID uiaProperty)
    {
        int uiaValue = 0;
        switch (kind)
        {
        case FirstValue::Bool: return PropertyValue::CreateBoolean(true);
        case FirstValue::Enum: return MakeRestartEnum(uiaProperty, uiaValue);
        case FirstValue::Double: return PropertyValue::CreateDouble(3.5);
        case FirstValue::String: return L"Restart";
        default: return MakeEmptyValue();
        }
    }

    // Checks the new value that the UIA client received for the first property of a factory.
    void VerifyRestartValue(FirstValue kind, PROPERTYID uiaProperty, const UiaEventRecord& record)
    {
        int uiaValue = 0;
        switch (kind)
        {
        case FirstValue::Bool:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_BOOL), static_cast<int>(record.valueType));
            VERIFY_ARE_EQUAL(1.0, record.number);
            break;
        case FirstValue::Enum:
            MakeRestartEnum(uiaProperty, uiaValue);
            VERIFY_ARE_EQUAL(static_cast<int>(VT_I4), static_cast<int>(record.valueType));
            VERIFY_ARE_EQUAL(static_cast<double>(uiaValue), record.number);
            break;
        case FirstValue::Double:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_R8), static_cast<int>(record.valueType));
            VERIFY_ARE_EQUAL(3.5, record.number);
            break;
        case FirstValue::String:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_BSTR), static_cast<int>(record.valueType));
            VerifyTextEquals(L"Restart", record.text);
            break;
        default:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_EMPTY), static_cast<int>(record.valueType));
            break;
        }
    }

    // The AutomationId of the Button that raises the change for the factory at the given index.
    std::wstring RestartSenderId(size_t index)
    {
        return L"Restart" + std::to_wstring(index);
    }

    const std::chrono::milliseconds c_eventTimeout(15000);

    std::vector<PatternIdentifiersFactory> GetFactories()
    {
        return
        {
            { L"Microsoft.UI.Xaml.Automation.AnnotationPatternIdentifiers", { 0x92D76915, 0x0CD3, 0x59CD, { 0x8A, 0xE0, 0xC9, 0x00, 0x46, 0x28, 0xBA, 0x1E } }, { 0x20A136E2, 0x4A47, 0x5DE5, { 0x9E, 0x1E, 0xEC, 0xFC, 0x6D, 0x92, 0xF5, 0x2A } },
                []() { return xa::AnnotationPatternIdentifiers::AuthorProperty; }, []() { return xa::AnnotationPatternIdentifiers::TargetProperty; },
                false, UIA_AnnotationAuthorPropertyId, FirstValue::String },
            { L"Microsoft.UI.Xaml.Automation.DockPatternIdentifiers", { 0x75574F99, 0xD145, 0x547E, { 0x97, 0x2B, 0x7D, 0x87, 0x9F, 0x93, 0xC0, 0x3E } }, { 0x02D5A72C, 0xF49D, 0x53A9, { 0xB9, 0xFB, 0xAF, 0x27, 0x19, 0xD1, 0x6C, 0xCF } },
                []() { return xa::DockPatternIdentifiers::DockPositionProperty; }, []() { return xa::DockPatternIdentifiers::DockPositionProperty; },
                true, UIA_DockDockPositionPropertyId, FirstValue::Enum },
            { L"Microsoft.UI.Xaml.Automation.DragPatternIdentifiers", { 0xAA2FDFD5, 0xFB45, 0x5D2B, { 0x8D, 0x92, 0xA8, 0xE7, 0xB0, 0x70, 0x61, 0xC2 } }, { 0x482EEE70, 0x0BFC, 0x5552, { 0x9E, 0x7D, 0x8D, 0xFF, 0xC5, 0x26, 0xB2, 0xF7 } },
                []() { return xa::DragPatternIdentifiers::IsGrabbedProperty; }, []() { return xa::DragPatternIdentifiers::GrabbedItemsProperty; },
                false, UIA_DragIsGrabbedPropertyId, FirstValue::Bool },
            { L"Microsoft.UI.Xaml.Automation.DropTargetPatternIdentifiers", { 0x133E8FF3, 0x1DDD, 0x5CBB, { 0xB9, 0x08, 0x14, 0x84, 0xD7, 0xC0, 0x4D, 0xA7 } }, { 0x6DA6F0BD, 0xB942, 0x5283, { 0xBE, 0x35, 0x50, 0x1A, 0xE8, 0x7F, 0x88, 0xC7 } },
                []() { return xa::DropTargetPatternIdentifiers::DropTargetEffectProperty; }, []() { return xa::DropTargetPatternIdentifiers::DropTargetEffectsProperty; },
                false, UIA_DropTargetDropTargetEffectPropertyId, FirstValue::String },
            { L"Microsoft.UI.Xaml.Automation.ExpandCollapsePatternIdentifiers", { 0xCEC15D9F, 0x8630, 0x569A, { 0x86, 0xA0, 0x52, 0x4B, 0xBE, 0xA6, 0x18, 0xFF } }, { 0x283101F4, 0xC40C, 0x55BF, { 0xA2, 0x3B, 0xD6, 0x2B, 0x73, 0xB6, 0xAA, 0x35 } },
                []() { return xa::ExpandCollapsePatternIdentifiers::ExpandCollapseStateProperty; }, []() { return xa::ExpandCollapsePatternIdentifiers::ExpandCollapseStateProperty; },
                true, UIA_ExpandCollapseExpandCollapseStatePropertyId, FirstValue::Enum },
            { L"Microsoft.UI.Xaml.Automation.GridItemPatternIdentifiers", { 0x93609087, 0x1114, 0x557D, { 0xB1, 0x7B, 0xF8, 0x01, 0xE4, 0x1C, 0xEB, 0xBB } }, { 0x8072BC18, 0x87D0, 0x5A02, { 0xA0, 0xA1, 0xF9, 0xAE, 0xC9, 0x68, 0xC0, 0xE7 } },
                []() { return xa::GridItemPatternIdentifiers::RowProperty; }, []() { return xa::GridItemPatternIdentifiers::ColumnProperty; },
                false, UIA_GridItemRowPropertyId, FirstValue::None },
            { L"Microsoft.UI.Xaml.Automation.GridPatternIdentifiers", { 0xE5E1E250, 0xC37C, 0x54A2, { 0x8C, 0x61, 0x1D, 0x9C, 0xCD, 0x3B, 0xB3, 0x9C } }, { 0xE861604C, 0x101F, 0x5A6D, { 0xA3, 0x08, 0x37, 0x14, 0xF5, 0x10, 0xF7, 0x44 } },
                []() { return xa::GridPatternIdentifiers::RowCountProperty; }, []() { return xa::GridPatternIdentifiers::ColumnCountProperty; },
                false, UIA_GridRowCountPropertyId, FirstValue::None },
            { L"Microsoft.UI.Xaml.Automation.MultipleViewPatternIdentifiers", { 0x70E4C847, 0x2B82, 0x5ECF, { 0xB8, 0x08, 0xE9, 0xD4, 0x53, 0xC1, 0xFE, 0x53 } }, { 0xAC71DAEF, 0xD094, 0x5C90, { 0x94, 0xAF, 0x1F, 0xA4, 0x74, 0xAB, 0x45, 0xFE } },
                []() { return xa::MultipleViewPatternIdentifiers::CurrentViewProperty; }, []() { return xa::MultipleViewPatternIdentifiers::SupportedViewsProperty; },
                false, UIA_MultipleViewCurrentViewPropertyId, FirstValue::None },
            { L"Microsoft.UI.Xaml.Automation.RangeValuePatternIdentifiers", { 0xC114DB37, 0x6A75, 0x5EF1, { 0xA5, 0x42, 0xD3, 0xB1, 0x3F, 0x92, 0xCB, 0xFE } }, { 0x0AAA9AD7, 0xF9B8, 0x52A1, { 0xBC, 0x96, 0x2A, 0x97, 0xFE, 0x38, 0x9E, 0xD0 } },
                []() { return xa::RangeValuePatternIdentifiers::MinimumProperty; }, []() { return xa::RangeValuePatternIdentifiers::MaximumProperty; },
                false, UIA_RangeValueMinimumPropertyId, FirstValue::Double },
            { L"Microsoft.UI.Xaml.Automation.ScrollPatternIdentifiers", { 0x04F1A4B8, 0xEDC7, 0x55F2, { 0x96, 0xDF, 0xA9, 0xC7, 0xE8, 0x09, 0x37, 0x2E } }, { 0x0F94F2F0, 0xE0D2, 0x5A24, { 0xB4, 0x15, 0x8D, 0x15, 0x06, 0xCE, 0x47, 0xAA } },
                []() { return xa::ScrollPatternIdentifiers::HorizontalViewSizeProperty; }, []() { return xa::ScrollPatternIdentifiers::VerticalViewSizeProperty; },
                false, UIA_ScrollHorizontalViewSizePropertyId, FirstValue::Double },
            { L"Microsoft.UI.Xaml.Automation.SelectionItemPatternIdentifiers", { 0xCE3A549D, 0xA2CB, 0x594D, { 0xA2, 0xA4, 0x44, 0x77, 0x8C, 0x09, 0xCC, 0xA5 } }, { 0x2B8EAD7C, 0x4E03, 0x5B84, { 0x9E, 0x34, 0x8B, 0x73, 0x84, 0xCB, 0xD8, 0x62 } },
                []() { return xa::SelectionItemPatternIdentifiers::IsSelectedProperty; }, []() { return xa::SelectionItemPatternIdentifiers::SelectionContainerProperty; },
                false, UIA_SelectionItemIsSelectedPropertyId, FirstValue::Bool },
            { L"Microsoft.UI.Xaml.Automation.SelectionPatternIdentifiers", { 0x401743D2, 0x1FBA, 0x5D05, { 0xB8, 0x9F, 0x63, 0x16, 0x76, 0x45, 0x32, 0x37 } }, { 0xF3ED111B, 0xB20A, 0x5E5E, { 0xA2, 0x32, 0x07, 0xF6, 0x07, 0xFD, 0x5C, 0x07 } },
                []() { return xa::SelectionPatternIdentifiers::CanSelectMultipleProperty; }, []() { return xa::SelectionPatternIdentifiers::SelectionProperty; },
                false, UIA_SelectionCanSelectMultiplePropertyId, FirstValue::Bool },
            { L"Microsoft.UI.Xaml.Automation.TableItemPatternIdentifiers", { 0xB4DE5D03, 0xA5B4, 0x5CA1, { 0x87, 0x15, 0x16, 0xC8, 0xC6, 0xA1, 0x0F, 0xCC } }, { 0x81D24BD7, 0x66FB, 0x53EF, { 0x9B, 0x32, 0xD0, 0x0F, 0x9C, 0x24, 0x0A, 0x14 } },
                []() { return xa::TableItemPatternIdentifiers::ColumnHeaderItemsProperty; }, []() { return xa::TableItemPatternIdentifiers::RowHeaderItemsProperty; },
                false, UIA_TableItemColumnHeaderItemsPropertyId, FirstValue::None },
            { L"Microsoft.UI.Xaml.Automation.TablePatternIdentifiers", { 0x3D7F9C0B, 0xFF8F, 0x50FA, { 0xBC, 0x01, 0x2C, 0xC3, 0xC2, 0xE0, 0x6E, 0x2C } }, { 0x3660935E, 0xBCBB, 0x5848, { 0x8E, 0x9A, 0x26, 0x48, 0x54, 0xF7, 0xA1, 0x9A } },
                []() { return xa::TablePatternIdentifiers::ColumnHeadersProperty; }, []() { return xa::TablePatternIdentifiers::RowOrColumnMajorProperty; },
                false, UIA_TableColumnHeadersPropertyId, FirstValue::None },
            { L"Microsoft.UI.Xaml.Automation.TogglePatternIdentifiers", { 0xA0D2DF4C, 0xBA59, 0x51D9, { 0x9C, 0x01, 0x03, 0x4D, 0x79, 0x41, 0xC2, 0x80 } }, { 0x862920B5, 0xDCB3, 0x5691, { 0xA4, 0x56, 0xC2, 0xF1, 0x5C, 0x47, 0x6D, 0xFB } },
                []() { return xa::TogglePatternIdentifiers::ToggleStateProperty; }, []() { return xa::TogglePatternIdentifiers::ToggleStateProperty; },
                true, UIA_ToggleToggleStatePropertyId, FirstValue::Enum },
            { L"Microsoft.UI.Xaml.Automation.TransformPatternIdentifiers", { 0x2348187B, 0xC50F, 0x5A0E, { 0xBC, 0x05, 0x30, 0x5A, 0xC7, 0x1B, 0x3B, 0x6B } }, { 0xCB7D84E4, 0x5429, 0x5188, { 0x8A, 0xA0, 0x5F, 0x96, 0x55, 0x8A, 0x87, 0x90 } },
                []() { return xa::TransformPatternIdentifiers::CanMoveProperty; }, []() { return xa::TransformPatternIdentifiers::CanRotateProperty; },
                false, UIA_TransformCanMovePropertyId, FirstValue::Bool },
            { L"Microsoft.UI.Xaml.Automation.ValuePatternIdentifiers", { 0xFB493395, 0xFB97, 0x59D5, { 0x93, 0x23, 0x46, 0x51, 0xCE, 0x96, 0x4B, 0x55 } }, { 0x2019FAF5, 0xCE64, 0x59A7, { 0xBC, 0x13, 0x06, 0x77, 0xC3, 0x14, 0x67, 0x24 } },
                []() { return xa::ValuePatternIdentifiers::ValueProperty; }, []() { return xa::ValuePatternIdentifiers::IsReadOnlyProperty; },
                false, UIA_ValueValuePropertyId, FirstValue::String },
            { L"Microsoft.UI.Xaml.Automation.WindowPatternIdentifiers", { 0xBEC579E1, 0x91BE, 0x5D8F, { 0xAA, 0xCA, 0x6A, 0xD8, 0x83, 0x98, 0x72, 0xD2 } }, { 0x06762744, 0xD3D7, 0x5441, { 0xB8, 0x79, 0x37, 0x36, 0x81, 0xD4, 0x7F, 0x64 } },
                []() { return xa::WindowPatternIdentifiers::IsModalProperty; }, []() { return xa::WindowPatternIdentifiers::WindowVisualStateProperty; },
                false, UIA_WindowIsModalPropertyId, FirstValue::Bool },
            { L"Microsoft.UI.Xaml.Automation.TransformPattern2Identifiers", { 0x6EF7595C, 0xDB8C, 0x51B0, { 0x87, 0x8B, 0x34, 0xB7, 0xEF, 0x12, 0xF4, 0xDA } }, { 0xD9876FF5, 0x89ED, 0x5333, { 0x81, 0x11, 0xAD, 0x25, 0xA2, 0x8B, 0xEE, 0x8B } },
                []() { return xa::TransformPattern2Identifiers::ZoomLevelProperty; }, []() { return xa::TransformPattern2Identifiers::MaxZoomProperty; },
                false, UIA_Transform2ZoomLevelPropertyId, FirstValue::Double },
            { L"Microsoft.UI.Xaml.Automation.SpreadsheetItemPatternIdentifiers", { 0xDCA2EC46, 0x8564, 0x5C9C, { 0xBA, 0x90, 0x2C, 0x08, 0x45, 0x5F, 0x69, 0x7B } }, { 0x7EB10F80, 0x8D3A, 0x59AD, { 0xA2, 0xB9, 0x05, 0xD8, 0xCE, 0xCF, 0x18, 0xDB } },
                []() { return xa::SpreadsheetItemPatternIdentifiers::FormulaProperty; }, []() { return xa::SpreadsheetItemPatternIdentifiers::FormulaProperty; },
                true, UIA_SpreadsheetItemFormulaPropertyId, FirstValue::String },
            { L"Microsoft.UI.Xaml.Automation.StylesPatternIdentifiers", { 0x13AECA5E, 0xB496, 0x5DF5, { 0xAE, 0xA5, 0x33, 0x0E, 0x1F, 0x04, 0x90, 0xEB } }, { 0xB232287A, 0xBC4C, 0x581E, { 0xA3, 0x3C, 0x3D, 0x6A, 0xEE, 0x10, 0xD0, 0x4B } },
                []() { return xa::StylesPatternIdentifiers::StyleIdProperty; }, []() { return xa::StylesPatternIdentifiers::ShapeProperty; },
                false, UIA_StylesStyleIdPropertyId, FirstValue::None },
        };
    }

    // Reads both sample properties twice and checks that they are non-null and stable, and that two different
    // properties of a class are different identifiers. Must run on the UI thread.
    void VerifyFactoryProperties(const PatternIdentifiersFactory& factory)
    {
        auto first = factory.firstProperty();
        auto firstAgain = factory.firstProperty();
        auto second = factory.secondProperty();
        auto secondAgain = factory.secondProperty();
        VERIFY_IS_NOT_NULL(first);
        VERIFY_IS_NOT_NULL(second);
        VERIFY_IS_TRUE(AreSameObject(first, firstAgain));
        VERIFY_IS_TRUE(AreSameObject(second, secondAgain));
        VERIFY_ARE_EQUAL(factory.sameProperty, AreSameObject(first, second));
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    bool PatternIdentifiersIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PatternIdentifiersIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PatternIdentifiersIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PatternIdentifiersIntegrationTests::VerifyPatternIdentifierFactoriesExposeTheirInterfaces()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            for (const auto& factory : GetFactories())
            {
                LOG_OUTPUT(L"Checking %s.", factory.runtimeClass);
                wrl::ComPtr<IActivationFactory> activationFactory;
                VERIFY_SUCCEEDED(::RoGetActivationFactory(wrl::Wrappers::HStringReference(factory.runtimeClass).Get(), IID_PPV_ARGS(&activationFactory)));
                VERIFY_IS_NOT_NULL(activationFactory.Get());
                if (!activationFactory)
                {
                    continue;
                }

                const auto iids = GetQueryableIids(activationFactory.Get());
                VERIFY_IS_TRUE(ContainsIid(iids, factory.instanceIid));
                VERIFY_IS_TRUE(ContainsIid(iids, factory.staticsIid));

                // Both public interfaces are implemented by the factory object itself.
                wrl::ComPtr<IUnknown> factoryIdentity;
                VERIFY_SUCCEEDED(activationFactory.As(&factoryIdentity));
                for (const auto& iid : { factory.instanceIid, factory.staticsIid })
                {
                    wrl::ComPtr<IUnknown> iface;
                    VERIFY_SUCCEEDED(activationFactory.Get()->QueryInterface(iid, reinterpret_cast<void**>(iface.GetAddressOf())));
                    wrl::ComPtr<IUnknown> ifaceIdentity;
                    if (iface)
                    {
                        VERIFY_SUCCEEDED(iface.As(&ifaceIdentity));
                    }
                    VERIFY_IS_TRUE(ifaceIdentity.Get() == factoryIdentity.Get());
                }

                // An interface the class does not implement is rejected.
                wrl::ComPtr<IUnknown> unrelated;
                VERIFY_ARE_EQUAL(E_NOINTERFACE, activationFactory.Get()->QueryInterface(__uuidof(IUIAutomationElement), reinterpret_cast<void**>(unrelated.GetAddressOf())));
                VERIFY_IS_NULL(unrelated.Get());

                VerifyFactoryProperties(factory);
            }
        });
    }

    void PatternIdentifiersIntegrationTests::VerifyPatternIdentifierPropertiesAfterXamlRestart()
    {
        TestCleanupWrapper cleanup;
        const auto factories = GetFactories();

        LOG_OUTPUT(L"Read the identifiers so every factory caches its properties.");
        RunOnUIThread([&]()
        {
            for (const auto& factory : factories)
            {
                VerifyFactoryProperties(factory);
            }
        });

        LOG_OUTPUT(L"Shut XAML down and initialize it again.");
        {
            // Initialize XAML again even if the shutdown throws, so the rest of the test and the cleanup run against
            // an initialized XAML.
            auto reinitialize = wil::scope_exit([&]() { TestServices::WindowHelper->InitializeXaml(); });
            TestServices::WindowHelper->ShutdownXaml();
        }

        // Each factory's change is raised from its own Button, so every delivered change is tied to the identifier that
        // raised it: an identifier recreated with the UIA property of another one is reported from the wrong sender.
        std::vector<xaml_controls::Button^> senders;
        auto releaseSenders = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { senders.clear(); });
        });
        RunOnUIThread([&]()
        {
            std::vector<std::wstring> ids;
            for (size_t i = 0; i < factories.size(); ++i)
            {
                ids.push_back(RestartSenderId(i));
            }
            senders = CreateSenderButtons(ids);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Subscribe a UIA client on the host element, for its subtree, to the UIA property of each factory's first identifier.");
        std::vector<PROPERTYID> propertyIds;
        for (const auto& factory : factories)
        {
            propertyIds.push_back(factory.firstUiaProperty);
        }
        wrl::ComPtr<IUIAutomation> automation;
        auto handler = RecordingUiaEventHandler::Create();
        auto removeHandlers = wil::scope_exit([&]()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (automation)
                {
                    automation->RemoveAllEventHandlers();
                }
                automation = nullptr;
            });
        });
        bool subscribed = false;
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            automation = CreateUiaClient();
            auto host = GetHostElement(automation.Get());
            if (!host)
            {
                return;
            }
            auto cacheRequest = CreateAutomationIdCacheRequest(automation.Get());
            VERIFY_SUCCEEDED(automation->AddPropertyChangedEventHandlerNativeArray(host.Get(), TreeScope_Subtree, cacheRequest.Get(), handler.Get(), propertyIds.data(), static_cast<int>(propertyIds.size())));
            subscribed = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(subscribed);
        if (!subscribed)
        {
            return;
        }

        LOG_OUTPUT(L"The identifiers read after the restart are valid and stable, and each change raised with them reaches the UIA client.");
        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < factories.size(); ++i)
            {
                const auto& factory = factories[i];
                VerifyFactoryProperties(factory);
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(senders[i]);
                VERIFY_IS_NOT_NULL(peer);
                if (peer)
                {
                    VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { peer->RaisePropertyChangedEvent(factory.firstProperty(), MakeEmptyValue(), MakeRestartValue(factory.firstValue, factory.firstUiaProperty)); }));
                }
            }
        });

        const bool allReceived = handler->WaitFor([&factories](const std::vector<UiaEventRecord>& records)
        {
            for (size_t i = 0; i < factories.size(); ++i)
            {
                if (!HasEvent(records, UiaEventKind::PropertyChanged, factories[i].firstUiaProperty, RestartSenderId(i).c_str()))
                {
                    return false;
                }
            }
            return true;
        }, c_eventTimeout);

        const auto records = handler->Snapshot();
        for (size_t i = 0; i < factories.size(); ++i)
        {
            const auto& factory = factories[i];
            const auto fromSender = RecordsFromSender(records, RestartSenderId(i));
            LOG_OUTPUT(L"%s: %u event(s) from its sender, expected UIA property %d.", factory.runtimeClass, static_cast<unsigned int>(fromSender.size()), static_cast<int>(factory.firstUiaProperty));
            // Each identifier was raised once from its own sender. The test host may deliver one in-proc UIA event more
            // than once, so at least one delivery is required, and every delivery from this sender must carry the
            // documented UIA property of the identifier and the value raised with it.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(static_cast<unsigned int>(fromSender.size()), 1u);
            for (const auto& record : fromSender)
            {
                if (record.kind != UiaEventKind::PropertyChanged || record.propertyId != factory.firstUiaProperty)
                {
                    LOG_OUTPUT(L"%s was reported as UIA property %d.", factory.runtimeClass, static_cast<int>(record.propertyId));
                }
                VERIFY_ARE_EQUAL(static_cast<int>(UiaEventKind::PropertyChanged), static_cast<int>(record.kind));
                VERIFY_ARE_EQUAL(static_cast<int>(factory.firstUiaProperty), static_cast<int>(record.propertyId));
                VerifyRestartValue(factory.firstValue, factory.firstUiaProperty, record);
            }
        }
        VERIFY_IS_TRUE(allReceived);
    }

} } } } } }
