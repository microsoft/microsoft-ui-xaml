// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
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

    // A ListViewItem template with the visual state groups ListViewItem drives. The item is not hit-test visible, so a
    // pointer over it cannot turn the selection states into their PointerOver variants.
    const wchar_t c_listViewItemMarkup[] =
        L"<ListViewItem xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' "
        L"xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' IsHitTestVisible='False'>"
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
        L"</ListViewItem>";

    namespace
    {
        VisualStateGroup^ FindVisualStateGroup(FrameworkElement^ templateRoot, String^ name)
        {
            auto groups = VisualStateManager::GetVisualStateGroups(templateRoot);
            for (unsigned int index = 0; index < groups->Size; ++index)
            {
                if (groups->GetAt(index)->Name == name)
                {
                    return groups->GetAt(index);
                }
            }
            return nullptr;
        }

        bool AreSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
            Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
            VERIFY_SUCCEEDED(reinterpret_cast<IUnknown*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
            return firstIdentity.Get() == secondIdentity.Get();
        }
    }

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
            VERIFY_ARE_STRINGS_EQUAL(L"Microsoft.UI.Xaml.VisualStateManager", manager->GetType()->FullName->Data());
        });
    }

    void CustomVisualStateManagerBatchContextIntegrationTests::ListViewItemStateChangeUsesCustomManager()
    {
        TestCleanupWrapper cleanup;

        ListViewItem^ item = nullptr;

        RunOnUIThread([&]()
        {
            item = safe_cast<ListViewItem^>(xaml_markup::XamlReader::Load(Platform::StringReference(c_listViewItemMarkup)));
            TestServices::WindowHelper->WindowContent = item;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(item->IsSelected);
            auto templateRoot = safe_cast<FrameworkElement^>(VisualTreeHelper::GetChild(item, 0));
            templateRoot->Tag = L"before-selection";

            auto commonStates = FindVisualStateGroup(templateRoot, L"CommonStates");
            VERIFY_IS_NOT_NULL(commonStates);

            VisualStateManager::SetCustomVisualStateManager(templateRoot, ref new SelectedMarkerVisualStateManager());

            item->IsSelected = true;
            VERIFY_ARE_STRINGS_EQUAL(L"custom-selected-state", safe_cast<String^>(templateRoot->Tag)->Data());
            VERIFY_IS_NOT_NULL(commonStates->CurrentState);
            VERIFY_ARE_STRINGS_EQUAL(L"Selected", commonStates->CurrentState->Name->Data());

            item->IsSelected = false;
            VERIFY_ARE_STRINGS_EQUAL(L"custom-normal-state", safe_cast<String^>(templateRoot->Tag)->Data());
            VERIFY_IS_NOT_NULL(commonStates->CurrentState);
            VERIFY_ARE_STRINGS_EQUAL(L"Normal", commonStates->CurrentState->Name->Data());
        });
    }

    void CustomVisualStateManagerBatchContextIntegrationTests::BaseVisualStateManagerAsCustomManagerAppliesStates()
    {
        TestCleanupWrapper cleanup;

        ListViewItem^ item = nullptr;
        RunOnUIThread([&]()
        {
            item = safe_cast<ListViewItem^>(xaml_markup::XamlReader::Load(Platform::StringReference(c_listViewItemMarkup)));
            TestServices::WindowHelper->WindowContent = item;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // A plain (non-derived) VisualStateManager installed as the custom manager runs the default logic.
            auto templateRoot = safe_cast<FrameworkElement^>(VisualTreeHelper::GetChild(item, 0));
            auto customManager = ref new VisualStateManager();
            VisualStateManager::SetCustomVisualStateManager(templateRoot, customManager);
            auto installedManager = VisualStateManager::GetCustomVisualStateManager(templateRoot);
            VERIFY_IS_NOT_NULL(installedManager);
            VERIFY_IS_TRUE(AreSameObject(customManager, installedManager));

            auto commonStates = FindVisualStateGroup(templateRoot, L"CommonStates");
            VERIFY_IS_NOT_NULL(commonStates);

            item->IsSelected = true;
            VERIFY_IS_NOT_NULL(commonStates->CurrentState);
            VERIFY_ARE_STRINGS_EQUAL(L"Selected", commonStates->CurrentState->Name->Data());

            VERIFY_IS_TRUE(VisualStateManager::GoToState(item, L"Normal", false));
            VERIFY_ARE_STRINGS_EQUAL(L"Normal", commonStates->CurrentState->Name->Data());
        });
    }

} } } } }
