// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <Microsoft.UI.Xaml.h>
#include <StringUtilities.h>
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>
#include "CustomVisualStateManagerBatchContextIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

    ref class SelectedMarkerVisualStateManager sealed : public VisualStateManager
    {
    public:
        bool GoToStateCore(
            Control^ control,
            FrameworkElement^ templateRoot,
            String^ stateName,
            VisualStateGroup^ group,
            VisualState^ state,
            bool useTransitions) override
        {
            if (stateName == L"Selected")
            {
                templateRoot->Tag = L"custom-selected-state";
            }
            else if (stateName == L"Normal")
            {
                templateRoot->Tag = L"custom-normal-state";
            }

            return VisualStateManager::GoToStateCore(
                control,
                templateRoot,
                stateName,
                group,
                state,
                useTransitions);
        }
    };

    bool CustomVisualStateManagerBatchContextIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CustomVisualStateManagerBatchContextIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CustomVisualStateManagerBatchContextIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CustomVisualStateManagerBatchContextIntegrationTests::BaseVisualStateManagerActivationReturnsExpectedInterface()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto manager = ref new VisualStateManager();
            VERIFY_IS_NOT_NULL(manager);
            if (manager == nullptr)
            {
                return;
            }

            auto runtimeType = manager->GetType();
            VERIFY_IS_NOT_NULL(runtimeType);
            if (runtimeType == nullptr)
            {
                return;
            }

            auto runtimeTypeName = runtimeType->FullName;
            VERIFY_IS_NOT_NULL(runtimeTypeName);
            if (runtimeTypeName != nullptr)
            {
                VERIFY_ARE_STRINGS_EQUAL(L"Microsoft.UI.Xaml.VisualStateManager", runtimeTypeName->Data());
            }

            Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::IVisualStateManager> managerInterface;
            Microsoft::WRL::ComPtr<IUnknown> managerIdentity;
            Microsoft::WRL::ComPtr<IUnknown> interfaceIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(manager)->QueryInterface(IID_PPV_ARGS(&managerInterface)));
            if (managerInterface.Get() == nullptr)
            {
                VERIFY_IS_NOT_NULL(managerInterface.Get());
                return;
            }

            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(manager)->QueryInterface(IID_PPV_ARGS(&managerIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(managerInterface.Get())->QueryInterface(IID_PPV_ARGS(&interfaceIdentity)));
            if (managerIdentity.Get() == nullptr || interfaceIdentity.Get() == nullptr)
            {
                VERIFY_IS_NOT_NULL(managerIdentity.Get());
                VERIFY_IS_NOT_NULL(interfaceIdentity.Get());
                return;
            }
            VERIFY_IS_TRUE(managerIdentity.Get() == interfaceIdentity.Get());
        });
    }

    void CustomVisualStateManagerBatchContextIntegrationTests::ListViewItemStateChangeUsesCustomManager()
    {
        TestCleanupWrapper cleanup;

        ListViewItem^ item = nullptr;
        FrameworkElement^ templateRoot = nullptr;
        VisualStateGroup^ commonStates = nullptr;
        SelectedMarkerVisualStateManager^ customManager = nullptr;

        RunOnUIThread([&]()
        {
            item = dynamic_cast<ListViewItem^>(xaml_markup::XamlReader::Load(
                L"<ListViewItem xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
                L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <ListViewItem.Template>"
                L"    <ControlTemplate TargetType='ListViewItem'>"
                L"      <Grid>"
                L"        <VisualStateManager.VisualStateGroups>"
                L"          <VisualStateGroup x:Name='FocusStates'>"
                L"            <VisualState x:Name='Unfocused' />"
                L"            <VisualState x:Name='Focused' />"
                L"            <VisualState x:Name='PointerFocused' />"
                L"          </VisualStateGroup>"
                L"          <VisualStateGroup x:Name='CommonStates'>"
                L"            <VisualState x:Name='Normal' />"
                L"            <VisualState x:Name='Selected' />"
                L"            <VisualState x:Name='PointerOver' />"
                L"            <VisualState x:Name='Pressed' />"
                L"            <VisualState x:Name='PointerOverSelected' />"
                L"            <VisualState x:Name='PressedSelected' />"
                L"          </VisualStateGroup>"
                L"          <VisualStateGroup x:Name='MultiSelectStates'>"
                L"            <VisualState x:Name='MultiSelectDisabled' />"
                L"            <VisualState x:Name='MultiSelectEnabled' />"
                L"          </VisualStateGroup>"
                L"          <VisualStateGroup x:Name='SelectionIndicatorStates'>"
                L"            <VisualState x:Name='SelectionIndicatorDisabled' />"
                L"            <VisualState x:Name='SelectionIndicatorEnabled' />"
                L"          </VisualStateGroup>"
                L"          <VisualStateGroup x:Name='EnabledStates'>"
                L"            <VisualState x:Name='Enabled' />"
                L"            <VisualState x:Name='Disabled' />"
                L"          </VisualStateGroup>"
                L"          <VisualStateGroup x:Name='ReorderHintStates'>"
                L"            <VisualState x:Name='NoReorderHint' />"
                L"            <VisualState x:Name='ReorderHint' />"
                L"          </VisualStateGroup>"
                L"          <VisualStateGroup x:Name='DragStates'>"
                L"            <VisualState x:Name='NotDragging' />"
                L"            <VisualState x:Name='Dragging' />"
                L"          </VisualStateGroup>"
                L"        </VisualStateManager.VisualStateGroups>"
                L"        <Border Background='Transparent' />"
                L"      </Grid>"
                L"    </ControlTemplate>"
                L"  </ListViewItem.Template>"
                L"</ListViewItem>"));

            if (item == nullptr)
            {
                VERIFY_IS_NOT_NULL(item);
                return;
            }
            TestServices::WindowHelper->WindowContent = item;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (item == nullptr)
            {
                VERIFY_IS_NOT_NULL(item);
                return;
            }
            VERIFY_IS_FALSE(item->IsSelected);
            templateRoot = dynamic_cast<FrameworkElement^>(VisualTreeHelper::GetChild(item, 0));
            if (templateRoot == nullptr)
            {
                VERIFY_IS_NOT_NULL(templateRoot);
                return;
            }
            templateRoot->Tag = L"before-selection";

            auto groups = VisualStateManager::GetVisualStateGroups(templateRoot);
            if (groups == nullptr)
            {
                VERIFY_IS_NOT_NULL(groups);
                return;
            }
            customManager = ref new SelectedMarkerVisualStateManager();
            VERIFY_IS_NOT_NULL(customManager);

            for (unsigned int index = 0; index < groups->Size; ++index)
            {
                auto candidate = groups->GetAt(index);
                if (candidate != nullptr && candidate->Name == L"CommonStates")
                {
                    commonStates = candidate;
                    break;
                }
            }
            if (commonStates == nullptr)
            {
                VERIFY_IS_NOT_NULL(commonStates);
                return;
            }

            VisualStateManager::SetCustomVisualStateManager(templateRoot, customManager);
            item->IsSelected = true;

            VERIFY_IS_TRUE(item->IsSelected);
            auto selectedMarker = dynamic_cast<String^>(templateRoot->Tag);
            VERIFY_IS_NOT_NULL(selectedMarker);
            if (selectedMarker != nullptr)
            {
                VERIFY_ARE_STRINGS_EQUAL(L"custom-selected-state", selectedMarker->Data());
            }
            auto currentState = commonStates->CurrentState;
            VERIFY_IS_NOT_NULL(currentState);
            if (currentState != nullptr)
            {
                auto currentStateName = currentState->Name;
                VERIFY_IS_NOT_NULL(currentStateName);
                if (currentStateName != nullptr)
                {
                    VERIFY_ARE_STRINGS_EQUAL(L"Selected", currentStateName->Data());
                }
            }

            item->IsSelected = false;
            VERIFY_IS_FALSE(item->IsSelected);
            auto normalMarker = dynamic_cast<String^>(templateRoot->Tag);
            VERIFY_IS_NOT_NULL(normalMarker);
            if (normalMarker != nullptr)
            {
                VERIFY_ARE_STRINGS_EQUAL(L"custom-normal-state", normalMarker->Data());
            }
            currentState = commonStates->CurrentState;
            VERIFY_IS_NOT_NULL(currentState);
            if (currentState != nullptr)
            {
                auto currentStateName = currentState->Name;
                VERIFY_IS_NOT_NULL(currentStateName);
                if (currentStateName != nullptr)
                {
                    VERIFY_ARE_STRINGS_EQUAL(L"Normal", currentStateName->Data());
                }
            }
        });
    }

} } } } }
