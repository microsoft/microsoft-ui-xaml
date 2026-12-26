// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CommandingContainerCoverageIntegrationTests.h"
#include "FeatureFlags.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <PopupsAndMenusTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

#if !WI_IS_FEATURE_PRESENT(Feature_CommandingImprovements)
    namespace
    {
        const wchar_t c_commandingContainerClass[] = L"Microsoft.UI.Xaml.Controls.CommandingContainer";

        // The CommandingContainer activation factory served by Microsoft.UI.Xaml.dll. The class is not registered in the
        // app manifest, so the factory is requested from the DLL directly, like ActivationIntegrationTests does.
        wrl::ComPtr<IActivationFactory> GetCommandingContainerFactory()
        {
            typedef HRESULT(WINAPI* DllGetActivationFactoryFn)(HSTRING, IActivationFactory**);
            HMODULE muxModule = nullptr;
            VERIFY_IS_TRUE(GetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, L"Microsoft.UI.Xaml.dll", &muxModule) == TRUE);
            auto getActivationFactory = reinterpret_cast<DllGetActivationFactoryFn>(GetProcAddress(muxModule, "DllGetActivationFactory"));
            VERIFY_IS_NOT_NULL(getActivationFactory);

            wrl::ComPtr<IActivationFactory> factory;
            VERIFY_SUCCEEDED(getActivationFactory(Platform::StringReference(c_commandingContainerClass).GetHSTRING(), &factory));
            VERIFY_IS_NOT_NULL(factory.Get());
            return factory;
        }

        xaml_controls::ContentPresenter^ ActivateCommandingContainer()
        {
            auto factory = GetCommandingContainerFactory();
            wrl::ComPtr<IInspectable> instance;
            VERIFY_SUCCEEDED(factory->ActivateInstance(&instance));
            auto container = dynamic_cast<xaml_controls::ContentPresenter^>(reinterpret_cast<Platform::Object^>(instance.Get()));
            VERIFY_IS_NOT_NULL(container);
            return container;
        }

        xaml_controls::Button^ CreateButton(Platform::String^ content)
        {
            auto button = ref new xaml_controls::Button();
            button->Content = content;
            return button;
        }

        // The DependencyProperty identifier a parsed Setter resolved for the given target type and property name.
        xaml::DependencyProperty^ ResolvePropertyThroughSetter(Platform::String^ targetType, Platform::String^ property)
        {
            auto style = safe_cast<xaml::Style^>(xaml_markup::XamlReader::Load(
                L"<Style xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='" + targetType + L"'>"
                L"<Setter Property='" + property + L"' Value='{x:Null}'/></Style>"));
            auto setter = safe_cast<xaml::Setter^>(style->Setters->GetAt(0));
            VERIFY_IS_NOT_NULL(setter->Property);
            return setter->Property;
        }
    }

    bool CommandingContainerCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CommandingContainerCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CommandingContainerCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CommandingContainerCoverageIntegrationTests::VerifyActivatedCommandingContainerHostsContentAndRoutesFocus()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::ContentPresenter^ container = nullptr;
        xaml_controls::StackPanel^ content = nullptr;
        xaml_controls::Button^ outsideButton = nullptr;
        xaml_controls::Button^ innerButton = nullptr;
        xaml_controls::TextBox^ innerTextBox = nullptr;
        // GotFocus original sources seen by an app handler on the container (UI thread only).
        auto focusLog = std::make_shared<std::vector<Platform::Object^>>();
        auto gotFocusRegistration = CreateSafeEventRegistration(xaml::UIElement, GotFocus);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The activation factory reports IActivationFactory among queryable interfaces.");
            auto factory = GetCommandingContainerFactory();
            PopupsAndMenusTestHelpers::VerifyReportedIidsAreQueryable(reinterpret_cast<Platform::Object^>(factory.Get()), __uuidof(IActivationFactory));

            container = ActivateCommandingContainer();
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(ref new Platform::String(c_commandingContainerClass), PopupsAndMenusTestHelpers::GetRuntimeClassName(container)));
            PopupsAndMenusTestHelpers::VerifyReportedIidsAreQueryable(container, __uuidof(xaml_controls::IContentPresenter^));

            LOG_OUTPUT(L"Two activations give two distinct containers.");
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(container, ActivateCommandingContainer()));

            root = ref new xaml_controls::StackPanel();
            outsideButton = CreateButton(L"Outside");
            content = ref new xaml_controls::StackPanel();
            innerButton = CreateButton(L"Inner button");
            innerTextBox = ref new xaml_controls::TextBox();
            innerTextBox->Width = 150;
            content->Children->Append(innerButton);
            content->Children->Append(innerTextBox);
            container->Content = content;
            gotFocusRegistration.Attach(container, ref new xaml::RoutedEventHandler([focusLog](Platform::Object^, xaml::RoutedEventArgs^ args)
            {
                focusLog->push_back(args->OriginalSource);
            }));
            root->Children->Append(outsideButton);
            root->Children->Append(container);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The container presents its Content like a ContentPresenter.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(container, xaml_media::VisualTreeHelper::GetParent(content)));
            VERIFY_IS_GREATER_THAN(innerButton->ActualWidth, 0.0);
            VERIFY_IS_GREATER_THAN(innerTextBox->ActualHeight, 0.0);
            VERIFY_IS_TRUE(container->ActualHeight >= content->ActualHeight);

            VERIFY_IS_TRUE(innerButton->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"GotFocus of content reaches app handlers on the container with the focused element as original source.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(innerButton, PopupsAndMenusTestHelpers::GetFocusedElement(root)));
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(focusLog->size()));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(innerButton, focusLog->back()));

            LOG_OUTPUT(L"Two focus changes in one UI tick: both GotFocus events arrive in order and the last one wins.");
            VERIFY_IS_TRUE(innerTextBox->Focus(xaml::FocusState::Keyboard));
            VERIFY_IS_TRUE(innerButton->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(innerButton, PopupsAndMenusTestHelpers::GetFocusedElement(root)));
            VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(focusLog->size()));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(innerTextBox, (*focusLog)[1]));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(innerButton, (*focusLog)[2]));

            LOG_OUTPUT(L"Focus outside the container is not reported by the container.");
            VERIFY_IS_TRUE(outsideButton->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(outsideButton, PopupsAndMenusTestHelpers::GetFocusedElement(root)));
            VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(focusLog->size()));

            LOG_OUTPUT(L"Leave the tree and enter it again.");
            unsigned int index = 0;
            VERIFY_IS_TRUE(root->Children->IndexOf(container, &index));
            root->Children->RemoveAt(index);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(container));
            root->Children->Append(container);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_GREATER_THAN(innerButton->ActualWidth, 0.0);
            VERIFY_IS_TRUE(innerTextBox->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(innerTextBox, PopupsAndMenusTestHelpers::GetFocusedElement(root)));
            VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(focusLog->size()));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(innerTextBox, focusLog->back()));
        });
    }

    void CommandingContainerCoverageIntegrationTests::VerifyCommandingTargetChangeClearsPreviousTargetsContainer()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::ContentPresenter^ container = nullptr;
        xaml_controls::Button^ targetA = nullptr;
        xaml_controls::Button^ targetB = nullptr;
        xaml::DependencyProperty^ commandingTargetProperty = nullptr;
        xaml::DependencyProperty^ commandingContainerProperty = nullptr;

        RunOnUIThread([&]()
        {
            commandingTargetProperty = ResolvePropertyThroughSetter(L"CommandingContainer", L"CommandingTarget");
            commandingContainerProperty = ResolvePropertyThroughSetter(L"Button", L"CommandingContainer.CommandingContainer");
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(commandingTargetProperty, commandingContainerProperty));

            container = ActivateCommandingContainer();
            auto label = ref new xaml_controls::TextBlock();
            label->Text = L"Commanding container";
            container->Content = label;
            targetA = CreateButton(L"Target A");
            targetB = CreateButton(L"Target B");
            root = ref new xaml_controls::StackPanel();
            root->Children->Append(targetA);
            root->Children->Append(targetB);

            LOG_OUTPUT(L"Set the commanding target before the container enters the tree.");
            container->SetValue(commandingTargetProperty, targetA);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetA, container->GetValue(commandingTargetProperty)));
            VERIFY_IS_TRUE(targetA->ReadLocalValue(commandingContainerProperty) == xaml::DependencyProperty::UnsetValue);

            root->Children->Append(container);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(targetA->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetA, PopupsAndMenusTestHelpers::GetFocusedElement(root)));

            LOG_OUTPUT(L"Switching the target resets the previous target's CommandingContainer value to a null local value.");
            // GetValue is null either way while the feature is disabled; only the null local value shows that the previous
            // target was reset.
            container->SetValue(commandingTargetProperty, targetB);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetB, container->GetValue(commandingTargetProperty)));
            VERIFY_IS_FALSE(targetA->ReadLocalValue(commandingContainerProperty) == xaml::DependencyProperty::UnsetValue);
            VERIFY_IS_NULL(targetA->GetValue(commandingContainerProperty));

            VERIFY_IS_TRUE(targetB->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetB, PopupsAndMenusTestHelpers::GetFocusedElement(root)));

            LOG_OUTPUT(L"The container leaves the tree and enters it again while it keeps its commanding target.");
            unsigned int index = 0;
            VERIFY_IS_TRUE(root->Children->IndexOf(container, &index));
            root->Children->RemoveAt(index);
            VERIFY_IS_TRUE(targetA->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetA, PopupsAndMenusTestHelpers::GetFocusedElement(root)));
            root->Children->Append(container);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetB, container->GetValue(commandingTargetProperty)));
            VERIFY_IS_TRUE(targetB->ReadLocalValue(commandingContainerProperty) == xaml::DependencyProperty::UnsetValue);
            VERIFY_IS_TRUE(targetB->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The commanding target still takes focus after the container re-entered the tree.");
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetB, PopupsAndMenusTestHelpers::GetFocusedElement(root)));

            LOG_OUTPUT(L"After the container leaves the tree, clearing the target resets the last target's value to a null local value too.");
            unsigned int index = 0;
            VERIFY_IS_TRUE(root->Children->IndexOf(container, &index));
            root->Children->RemoveAt(index);
            container->ClearValue(commandingTargetProperty);
            VERIFY_IS_NULL(container->GetValue(commandingTargetProperty));
            VERIFY_IS_FALSE(targetB->ReadLocalValue(commandingContainerProperty) == xaml::DependencyProperty::UnsetValue);
            VERIFY_IS_NULL(targetB->GetValue(commandingContainerProperty));

            LOG_OUTPUT(L"The previous targets stay usable.");
            VERIFY_IS_TRUE(targetA->Focus(xaml::FocusState::Keyboard));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(targetA, PopupsAndMenusTestHelpers::GetFocusedElement(root)));
        });
    }

#endif
} } } } } }
