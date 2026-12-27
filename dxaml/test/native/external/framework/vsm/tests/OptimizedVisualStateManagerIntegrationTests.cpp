// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "OptimizedVisualStateManagerIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::WRL;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

    namespace
    {
        // A ContentControl whose template has no visual state groups.
        const wchar_t c_plainTemplateMarkup[] =
            L"<ContentControl xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
            L"  <ContentControl.Template>"
            L"    <ControlTemplate TargetType='ContentControl'>"
            L"      <Grid x:Name='PlainTemplateRoot' />"
            L"    </ControlTemplate>"
            L"  </ContentControl.Template>"
            L"</ContentControl>";

        struct StateEventCounts
        {
            int changing = 0;
            int changed = 0;
        };

        void FailOnUnexpectedException(const wchar_t* operation, Exception^ e)
        {
            std::wstring message;
            if (e->Message != nullptr)
            {
                message = e->Message->Data();
            }
            LOG_OUTPUT(L"%s threw 0x%08X: %s", operation, static_cast<unsigned int>(e->HResult), message.c_str());
            VERIFY_FAIL(L"Unexpected exception.");
        }

        // Must be called on the UI thread.
        bool CallGoToState(Control^ control, const wchar_t* stateName, bool useTransitions)
        {
            bool wentToState = false;
            try
            {
                wentToState = VisualStateManager::GoToState(control, ref new String(stateName), useTransitions);
            }
            catch (Exception^ e)
            {
                FailOnUnexpectedException(L"GoToState", e);
            }
            return wentToState;
        }

        bool IsSameObject(Object^ first, Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }

            ComPtr<IUnknown> firstIdentity;
            ComPtr<IUnknown> secondIdentity;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(firstIdentity.GetAddressOf())));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(__uuidof(IUnknown), reinterpret_cast<void**>(secondIdentity.GetAddressOf())));
            return firstIdentity.Get() == secondIdentity.Get();
        }

        VisualStateGroup^ FindGroup(::Windows::Foundation::Collections::IVector<VisualStateGroup^>^ groups, const wchar_t* name)
        {
            for (unsigned int i = 0; i < groups->Size; ++i)
            {
                auto group = groups->GetAt(i);
                if (group->Name != nullptr && std::wstring(group->Name->Data()) == name)
                {
                    return group;
                }
            }
            return nullptr;
        }

        // Owns the scene and releases the XAML references on the UI thread. Declare it after the
        // TestCleanupWrapper, so the references are released before the window content is reset.
        struct EmptyStateNameFixture
        {
            EmptyStateNameFixture() = default;
            EmptyStateNameFixture(const EmptyStateNameFixture&) = delete;
            EmptyStateNameFixture& operator=(const EmptyStateNameFixture&) = delete;

            ~EmptyStateNameFixture()
            {
                RunOnUIThread([this]()
                {
                    button = nullptr;
                    plainControl = nullptr;
                });
            }

            Button^ button;
            ContentControl^ plainControl;
        };
    }

    bool OptimizedVisualStateManagerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool OptimizedVisualStateManagerIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool OptimizedVisualStateManagerIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void OptimizedVisualStateManagerIntegrationTests::VerifyGoToStateWithEmptyNameOnOptimizedVsm()
    {
        TestCleanupWrapper cleanup;
        EmptyStateNameFixture fixture;

        // State event bookkeeping outlives the first UI-thread callback, so CurrentStateChanged (raised
        // asynchronously) can be checked once the UI thread is idle. The handlers capture only the shared counts.
        auto counts = std::make_shared<StateEventCounts>();
        std::vector<std::pair<VisualStateGroup^, ::Windows::Foundation::EventRegistrationToken>> changingTokens;
        std::vector<std::pair<VisualStateGroup^, ::Windows::Foundation::EventRegistrationToken>> changedTokens;
        VisualStateGroup^ commonStatesGroup = nullptr;
        VisualState^ pointerOverVisualState = nullptr;
        auto releaseOnUIThread = wil::scope_exit([&]()
        {
            RunOnUIThread([&]()
            {
                for (auto& registration : changingTokens)
                {
                    registration.first->CurrentStateChanging -= registration.second;
                }
                for (auto& registration : changedTokens)
                {
                    registration.first->CurrentStateChanged -= registration.second;
                }
                changingTokens.clear();
                changedTokens.clear();
                commonStatesGroup = nullptr;
                pointerOverVisualState = nullptr;
            });
        });

        RunOnUIThread([&]()
        {
            try
            {
                fixture.button = ref new Button();
                fixture.button->Content = L"Button";
                fixture.plainControl = safe_cast<ContentControl^>(XamlReader::Load(ref new String(c_plainTemplateMarkup)));

                auto root = ref new StackPanel();
                root->Children->Append(fixture.button);
                root->Children->Append(fixture.plainControl);
                TestServices::WindowHelper->WindowContent = root;
            }
            catch (Exception^ e)
            {
                FailOnUnexpectedException(L"Loading the scene", e);
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            try
            {
                auto button = fixture.button;
                auto plainControl = fixture.plainControl;
                VERIFY_IS_NOT_NULL(button);
                VERIFY_IS_NOT_NULL(plainControl);

                VERIFY_ARE_EQUAL(1, VisualTreeHelper::GetChildrenCount(button), L"The default Button template must be applied.");
                auto buttonTemplateRoot = dynamic_cast<FrameworkElement^>(VisualTreeHelper::GetChild(button, 0));
                VERIFY_IS_NOT_NULL(buttonTemplateRoot);

                VERIFY_ARE_EQUAL(1, VisualTreeHelper::GetChildrenCount(plainControl), L"The plain template must be applied.");
                auto plainTemplateRoot = dynamic_cast<Grid^>(VisualTreeHelper::GetChild(plainControl, 0));
                VERIFY_IS_NOT_NULL(plainTemplateRoot);
                VERIFY_ARE_EQUAL(std::wstring(L"PlainTemplateRoot"), std::wstring(plainTemplateRoot->Name->Data()));

                // The Button's visual state groups are deliberately not read before the empty-name calls: reading them
                // materializes the groups of the compiled default template, after which GoToState no longer resolves
                // states from the compiled template data. For the same reason no CurrentStateChanging/CurrentStateChanged
                // handlers can be attached here (attaching needs the groups); events are checked below once the groups exist.
                LOG_OUTPUT(L"Put the default-styled Button into a known state through its compiled template.");
                VERIFY_IS_TRUE(CallGoToState(button, L"PointerOver", false));

                struct EmptyNameCase
                {
                    const wchar_t* description;
                    Control^ control;
                    bool useTransitions;
                };

                const EmptyNameCase cases[] =
                {
                    { L"default-styled Button, without transitions", button, false },
                    { L"default-styled Button, with transitions", button, true },
                    { L"template without visual states, without transitions", plainControl, false },
                    { L"template without visual states, with transitions", plainControl, true },
                };

                for (const auto& testCase : cases)
                {
                    LOG_OUTPUT(L"GoToState with an empty name on a %s must return false.", testCase.description);
                    VERIFY_IS_FALSE(CallGoToState(testCase.control, L"", testCase.useTransitions));
                }

                LOG_OUTPUT(L"A template without visual state groups has no named states either, and gains no groups.");
                VERIFY_IS_FALSE(CallGoToState(plainControl, L"Normal", false));
                VERIFY_ARE_EQUAL(0u, VisualStateManager::GetVisualStateGroups(plainTemplateRoot)->Size);

                LOG_OUTPUT(L"Materializing the Button's groups shows the empty-name calls left the state set before them.");
                auto groups = VisualStateManager::GetVisualStateGroups(buttonTemplateRoot);
                VERIFY_IS_NOT_NULL(groups);
                auto commonStates = FindGroup(groups, L"CommonStates");
                VERIFY_IS_NOT_NULL(commonStates, L"The default Button template must have a CommonStates group.");
                auto pointerOverState = commonStates->CurrentState;
                VERIFY_IS_NOT_NULL(pointerOverState);
                VERIFY_ARE_EQUAL(std::wstring(L"PointerOver"), std::wstring(pointerOverState->Name->Data()));

                LOG_OUTPUT(L"With the groups materialized, empty-name calls still return false, raise no state events and keep the current state.");
                commonStatesGroup = commonStates;
                pointerOverVisualState = pointerOverState;
            }
            catch (Exception^ e)
            {
                FailOnUnexpectedException(L"The empty state name scenario on the compiled template", e);
            }
        });

        // Let any state event of the earlier PointerOver change be delivered before handlers are attached.
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            try
            {
                auto button = fixture.button;
                auto commonStates = commonStatesGroup;
                auto pointerOverState = pointerOverVisualState;
                VERIFY_IS_NOT_NULL(commonStates);
                VERIFY_IS_NOT_NULL(pointerOverState);
                VERIFY_IS_TRUE(IsSameObject(commonStates->CurrentState, pointerOverState), L"Precondition: the Button is still in PointerOver.");
                auto groups = VisualStateManager::GetVisualStateGroups(safe_cast<FrameworkElement^>(VisualTreeHelper::GetChild(button, 0)));
                VERIFY_IS_NOT_NULL(groups);

                for (unsigned int i = 0; i < groups->Size; ++i)
                {
                    auto group = groups->GetAt(i);
                    changingTokens.emplace_back(group, group->CurrentStateChanging += ref new VisualStateChangedEventHandler(
                        [counts](Object^ sender, VisualStateChangedEventArgs^ args)
                        {
                            ++counts->changing;
                        }));
                    changedTokens.emplace_back(group, group->CurrentStateChanged += ref new VisualStateChangedEventHandler(
                        [counts](Object^ sender, VisualStateChangedEventArgs^ args)
                        {
                            ++counts->changed;
                        }));
                }

                VERIFY_IS_FALSE(CallGoToState(button, L"", false));
                VERIFY_IS_FALSE(CallGoToState(button, L"", true));
                VERIFY_ARE_EQUAL(0, counts->changing);
                VERIFY_ARE_EQUAL(0, counts->changed);
                VERIFY_IS_TRUE(IsSameObject(commonStates->CurrentState, pointerOverState), L"The current state must be unchanged.");

                LOG_OUTPUT(L"A named state change raises one CurrentStateChanging and one CurrentStateChanged; both are delivered asynchronously.");
                VERIFY_IS_TRUE(CallGoToState(button, L"Normal", false));
                VERIFY_IS_NOT_NULL(commonStates->CurrentState);
                VERIFY_ARE_EQUAL(std::wstring(L"Normal"), std::wstring(commonStates->CurrentState->Name->Data()));
            }
            catch (Exception^ e)
            {
                FailOnUnexpectedException(L"The empty state name scenario", e);
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Once all state events have been delivered, only the named change produced events: the empty-name calls raised none.
            LOG_OUTPUT(L"After idle: CurrentStateChanging=%d, CurrentStateChanged=%d", counts->changing, counts->changed);
            VERIFY_ARE_EQUAL(1, counts->changing);
            VERIFY_ARE_EQUAL(1, counts->changed);
            VERIFY_IS_NOT_NULL(commonStatesGroup);
            if (commonStatesGroup != nullptr)
            {
                VERIFY_IS_FALSE(IsSameObject(commonStatesGroup->CurrentState, pointerOverVisualState), L"The named change must have left PointerOver.");
            }
        });
    }

} } } } }
