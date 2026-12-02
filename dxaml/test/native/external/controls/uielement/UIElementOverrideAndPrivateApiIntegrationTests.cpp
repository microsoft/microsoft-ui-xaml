// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "UIElementOverrideAndPrivateApiIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace UIElementOverrideTestTypes {

    // A StackPanel that records, for every OnDisconnectVisualChildren call, how many visual children it had.
    ref class DisconnectTrackingPanel sealed : public xaml_controls::StackPanel
    {
    public:
        property int DisconnectCallCount
        {
            int get() { return static_cast<int>(m_childCounts.size()); }
        }

        int ChildCountAtCall(int index)
        {
            return m_childCounts[static_cast<size_t>(index)];
        }

    protected:
        void OnDisconnectVisualChildren() override
        {
            m_childCounts.push_back(xaml_media::VisualTreeHelper::GetChildrenCount(this));
            xaml_controls::StackPanel::OnDisconnectVisualChildren();
        }

    private:
        std::vector<int> m_childCounts;
    };

    // A Grid that exposes the base UIElement.FindSubElementsForTouchTargeting implementation.
    ref class TouchTargetingGrid sealed : public xaml_controls::Grid
    {
    public:
        wfc::IIterable<wfc::IIterable<wf::Point>^>^ CallBaseFindSubElementsForTouchTargeting(wf::Point point, wf::Rect boundingRect)
        {
            return xaml_controls::Grid::FindSubElementsForTouchTargeting(point, boundingRect);
        }
    };

    // A Control whose OnCreateAutomationPeer override throws while FailPeerCreation is set.
    ref class PeerFailureControl sealed : public xaml_controls::Control
    {
    public:
        PeerFailureControl() : m_createCallCount(0) {}

        property bool FailPeerCreation;

        property int CreateCallCount
        {
            int get() { return m_createCallCount; }
        }

    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            ++m_createCallCount;
            if (FailPeerCreation)
            {
                throw ref new Platform::AccessDeniedException();
            }
            return ref new xaml_automation_peers::FrameworkElementAutomationPeer(this);
        }

    private:
        int m_createCallCount;
    };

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

    // Records IsEnabledChanged notifications as (OldValue, NewValue) pairs.
    struct IsEnabledChangedLog
    {
        std::vector<std::pair<bool, bool>> changes;
    };

    xaml::DependencyPropertyChangedEventHandler^ MakeIsEnabledChangedHandler(std::shared_ptr<IsEnabledChangedLog> log)
    {
        return ref new xaml::DependencyPropertyChangedEventHandler([log](Platform::Object^, xaml::DependencyPropertyChangedEventArgs^ args)
        {
            log->changes.emplace_back(safe_cast<bool>(args->OldValue), safe_cast<bool>(args->NewValue));
        });
    }

    void VerifyLastIsEnabledChange(const std::shared_ptr<IsEnabledChangedLog>& log, size_t expectedCount, bool expectedNewValue)
    {
        VERIFY_ARE_EQUAL(expectedCount, log->changes.size());
        if (expectedCount > 0 && log->changes.size() == expectedCount)
        {
            VERIFY_ARE_EQUAL(!expectedNewValue, log->changes.back().first);
            VERIFY_ARE_EQUAL(expectedNewValue, log->changes.back().second);
        }
    }

} // namespace UIElementOverrideTestTypes

using namespace UIElementOverrideTestTypes;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace UIElement {

    bool UIElementOverrideAndPrivateApiIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool UIElementOverrideAndPrivateApiIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool UIElementOverrideAndPrivateApiIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyDisconnectChildrenRecursiveCallsOnDisconnectVisualChildren()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ windowRoot = nullptr;
        xaml_controls::Grid^ disconnectRoot = nullptr;
        DisconnectTrackingPanel^ panel = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::Button^ untouchedButton = nullptr;
        Platform::String^ untouchedContent = L"untouched";
        Platform::String^ untouchedTag = L"untouchedTag";
        Platform::String^ untouchedContext = L"untouchedContext";

        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->Content = L"button";
            button->Tag = L"buttonTag";
            button->DataContext = L"buttonContext";

            panel = ref new DisconnectTrackingPanel();
            panel->Tag = L"panelTag";
            panel->DataContext = L"panelContext";
            panel->Children->Append(button);

            disconnectRoot = ref new xaml_controls::Grid();
            disconnectRoot->Children->Append(panel);

            untouchedButton = ref new xaml_controls::Button();
            untouchedButton->Content = untouchedContent;
            untouchedButton->Tag = untouchedTag;
            untouchedButton->DataContext = untouchedContext;

            windowRoot = ref new xaml_controls::Grid();
            windowRoot->Children->Append(disconnectRoot);
            windowRoot->Children->Append(untouchedButton);
            TestServices::WindowHelper->WindowContent = windowRoot;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, panel->DisconnectCallCount);
            VERIFY_ARE_EQUAL(1, xaml_media::VisualTreeHelper::GetChildrenCount(panel));
            VERIFY_IS_GREATER_THAN(xaml_media::VisualTreeHelper::GetChildrenCount(button), 0);

            LOG_OUTPUT(L"Remove the subtree from the window, then disconnect it.");
            unsigned int index = 0;
            VERIFY_IS_TRUE(windowRoot->Children->IndexOf(disconnectRoot, &index));
            windowRoot->Children->RemoveAt(index);
            xaml_media::VisualTreeHelper::DisconnectChildrenRecursive(disconnectRoot);

            LOG_OUTPUT(L"The override runs while the panel still has its child, and the children are cleared afterwards.");
            VERIFY_IS_GREATER_THAN_OR_EQUAL(panel->DisconnectCallCount, 1);
            if (panel->DisconnectCallCount >= 1)
            {
                VERIFY_ARE_EQUAL(1, panel->ChildCountAtCall(0));
            }

            VERIFY_ARE_EQUAL(0u, disconnectRoot->Children->Size);
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(disconnectRoot));
            VERIFY_ARE_EQUAL(0u, panel->Children->Size);
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(panel));
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(button));

            LOG_OUTPUT(L"FrameworkElement state of the disconnected panel and button is cleared, including the button's template children.");
            VERIFY_IS_NULL(panel->Tag);
            VERIFY_IS_NULL(panel->DataContext);
            VERIFY_IS_NULL(button->Tag);
            VERIFY_IS_NULL(button->DataContext);
            VERIFY_IS_NULL(button->Content);
            VERIFY_ARE_EQUAL(0, xaml_media::VisualTreeHelper::GetChildrenCount(button));

            LOG_OUTPUT(L"The button outside the disconnected subtree is unchanged.");
            VERIFY_ARE_EQUAL(untouchedContent, safe_cast<Platform::String^>(untouchedButton->Content));
            VERIFY_ARE_EQUAL(untouchedTag, safe_cast<Platform::String^>(untouchedButton->Tag));
            VERIFY_ARE_EQUAL(untouchedContext, safe_cast<Platform::String^>(untouchedButton->DataContext));
            VERIFY_IS_GREATER_THAN(xaml_media::VisualTreeHelper::GetChildrenCount(untouchedButton), 0);
            VERIFY_ARE_EQUAL(1u, windowRoot->Children->Size);
        });
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyPrivateStaticsInternalIsEnabled()
    {
        TestCleanupWrapper cleanup;

        xaml::IUIElementStaticsPrivate^ statics = nullptr;
        xaml_controls::StackPanel^ panel = nullptr;
        xaml_controls::StackPanel^ innerPanel = nullptr;
        xaml_controls::Button^ enabledButton = nullptr;
        xaml_controls::Button^ lockedButton = nullptr;
        xaml_controls::Button^ nestedButton = nullptr;
        xaml_controls::Button^ outsideButton = nullptr;
        auto enabledLog = std::make_shared<IsEnabledChangedLog>();
        auto lockedLog = std::make_shared<IsEnabledChangedLog>();
        auto nestedLog = std::make_shared<IsEnabledChangedLog>();
        auto outsideLog = std::make_shared<IsEnabledChangedLog>();
        auto enabledRegistration = CreateSafeEventRegistration(xaml_controls::Button, IsEnabledChanged);
        auto lockedRegistration = CreateSafeEventRegistration(xaml_controls::Button, IsEnabledChanged);
        auto nestedRegistration = CreateSafeEventRegistration(xaml_controls::Button, IsEnabledChanged);
        auto outsideRegistration = CreateSafeEventRegistration(xaml_controls::Button, IsEnabledChanged);

        RunOnUIThread([&]()
        {
            Microsoft::WRL::ComPtr<IActivationFactory> factory;
            VERIFY_SUCCEEDED(RoGetActivationFactory(
                Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.UIElement").Get(),
                IID_PPV_ARGS(&factory)));
            // IUIElementStaticsPrivate is a private interface that Microsoft.ui.xaml.dll exports on the UIElement
            // activation factory (private merged winmd); the oracle below checks only public IsEnabled effects.
            statics = dynamic_cast<xaml::IUIElementStaticsPrivate^>(reinterpret_cast<Platform::Object^>(factory.Get()));

            enabledButton = ref new xaml_controls::Button();
            enabledButton->Content = L"enabled";
            lockedButton = ref new xaml_controls::Button();
            lockedButton->Content = L"locked";
            lockedButton->IsEnabled = false;
            nestedButton = ref new xaml_controls::Button();
            nestedButton->Content = L"nested";
            outsideButton = ref new xaml_controls::Button();
            outsideButton->Content = L"outside";

            innerPanel = ref new xaml_controls::StackPanel();
            innerPanel->Children->Append(nestedButton);
            panel = ref new xaml_controls::StackPanel();
            panel->Children->Append(enabledButton);
            panel->Children->Append(lockedButton);
            panel->Children->Append(innerPanel);

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(panel);
            root->Children->Append(outsideButton);
            TestServices::WindowHelper->WindowContent = root;

            enabledRegistration.Attach(enabledButton, MakeIsEnabledChangedHandler(enabledLog));
            lockedRegistration.Attach(lockedButton, MakeIsEnabledChangedHandler(lockedLog));
            nestedRegistration.Attach(nestedButton, MakeIsEnabledChangedHandler(nestedLog));
            outsideRegistration.Attach(outsideButton, MakeIsEnabledChangedHandler(outsideLog));
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasStatics = false;
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(statics);
            if (!statics)
            {
                return;
            }
            hasStatics = true;

            LOG_OUTPUT(L"InternalGetIsEnabled reports the effective IsEnabled state.");
            VERIFY_IS_TRUE(statics->InternalGetIsEnabled(panel));
            VERIFY_IS_TRUE(statics->InternalGetIsEnabled(enabledButton));
            VERIFY_IS_FALSE(statics->InternalGetIsEnabled(lockedButton));
            VERIFY_IS_TRUE(statics->InternalGetIsEnabled(nestedButton));

            LOG_OUTPUT(L"Disabling the panel disables every descendant control, like a disabled parent control does.");
            statics->InternalPutIsEnabled(panel, false);
            VERIFY_IS_FALSE(statics->InternalGetIsEnabled(panel));
            VERIFY_IS_FALSE(statics->InternalGetIsEnabled(innerPanel));
            VERIFY_IS_FALSE(enabledButton->IsEnabled);
            VERIFY_IS_FALSE(nestedButton->IsEnabled);
            VERIFY_IS_FALSE(statics->InternalGetIsEnabled(nestedButton));
            VERIFY_IS_FALSE(lockedButton->IsEnabled);
            VERIFY_IS_TRUE(outsideButton->IsEnabled);
            VERIFY_IS_TRUE(statics->InternalGetIsEnabled(outsideButton));
        });
        if (!hasStatics)
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"IsEnabledChanged was raised only for the controls whose state changed.");
            VerifyLastIsEnabledChange(enabledLog, 1, false);
            VerifyLastIsEnabledChange(nestedLog, 1, false);
            VerifyLastIsEnabledChange(lockedLog, 0, false);
            VerifyLastIsEnabledChange(outsideLog, 0, false);

            LOG_OUTPUT(L"Enabling the panel re-enables the descendants, except the control whose own IsEnabled is false.");
            statics->InternalPutIsEnabled(panel, true);
            VERIFY_IS_TRUE(statics->InternalGetIsEnabled(panel));
            VERIFY_IS_TRUE(enabledButton->IsEnabled);
            VERIFY_IS_TRUE(nestedButton->IsEnabled);
            VERIFY_IS_TRUE(statics->InternalGetIsEnabled(innerPanel));
            VERIFY_IS_FALSE(lockedButton->IsEnabled);
            VERIFY_IS_FALSE(statics->InternalGetIsEnabled(lockedButton));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyLastIsEnabledChange(enabledLog, 2, true);
            VerifyLastIsEnabledChange(nestedLog, 2, true);
            VerifyLastIsEnabledChange(lockedLog, 0, false);
            VerifyLastIsEnabledChange(outsideLog, 0, false);

            LOG_OUTPUT(L"Enabling an already enabled panel changes nothing.");
            statics->InternalPutIsEnabled(panel, true);
            VERIFY_IS_TRUE(enabledButton->IsEnabled);
            VERIFY_IS_FALSE(lockedButton->IsEnabled);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyLastIsEnabledChange(enabledLog, 2, true);
            VerifyLastIsEnabledChange(nestedLog, 2, true);
            VerifyLastIsEnabledChange(lockedLog, 0, false);
            VerifyLastIsEnabledChange(outsideLog, 0, false);
        });
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyFindSubElementsForTouchTargetingBaseImplementation()
    {
        TestCleanupWrapper cleanup;

        TouchTargetingGrid^ liveGrid = nullptr;
        TouchTargetingGrid^ detachedGrid = nullptr;

        RunOnUIThread([&]()
        {
            liveGrid = ref new TouchTargetingGrid();
            liveGrid->Width = 100;
            liveGrid->Height = 100;
            liveGrid->Children->Append(ref new xaml_controls::Button());
            detachedGrid = ref new TouchTargetingGrid();

            auto root = ref new xaml_controls::Grid();
            root->Children->Append(liveGrid);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            struct TouchCase { const wchar_t* name; wf::Point point; wf::Rect bounds; };
            const TouchCase cases[] =
            {
                { L"point inside the bounds", wf::Point(10, 10), wf::Rect(0, 0, 20, 20) },
                { L"point outside the bounds", wf::Point(500, 500), wf::Rect(0, 0, 20, 20) },
                { L"empty bounds", wf::Point(0, 0), wf::Rect(0, 0, 0, 0) },
            };

            for (const auto& testCase : cases)
            {
                LOG_OUTPUT(L"Base FindSubElementsForTouchTargeting with %s returns null.", testCase.name);
                VERIFY_IS_NULL(liveGrid->CallBaseFindSubElementsForTouchTargeting(testCase.point, testCase.bounds));
                VERIFY_IS_NULL(detachedGrid->CallBaseFindSubElementsForTouchTargeting(testCase.point, testCase.bounds));
            }
            VERIFY_ARE_EQUAL(1u, liveGrid->Children->Size);
        });
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyLayoutAndSetterArgumentValidation()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        xaml_controls::Border^ border = nullptr;
        wf::Size desiredSize = {};
        wf::Size renderSize = {};

        RunOnUIThread([&]()
        {
            border = ref new xaml_controls::Border();
            border->Width = 50;
            border->Height = 40;
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->VerticalAlignment = xaml::VerticalAlignment::Top;

            auto root = ref new xaml_controls::Grid();
            root->Children->Append(border);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            desiredSize = border->DesiredSize;
            renderSize = border->RenderSize;
            VERIFY_ARE_EQUAL(50.0f, desiredSize.Width);
            VERIFY_ARE_EQUAL(40.0f, desiredSize.Height);
            VERIFY_ARE_EQUAL(50.0f, renderSize.Width);
            VERIFY_ARE_EQUAL(40.0f, renderSize.Height);
        });

        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();

        struct LayoutCase { const wchar_t* name; bool isArrange; float x; float y; float width; float height; };
        const LayoutCase layoutCases[] =
        {
            { L"Measure Width=NaN", false, 0, 0, nan, 100 },
            { L"Measure Height=NaN", false, 0, 0, 100, nan },
            { L"Measure Width=Height=NaN", false, 0, 0, nan, nan },
            { L"Arrange Width=+Inf", true, 0, 0, inf, 40 },
            { L"Arrange Height=+Inf", true, 0, 0, 50, inf },
            { L"Arrange Width=NaN", true, 0, 0, nan, 40 },
            { L"Arrange Height=NaN", true, 0, 0, 50, nan },
            { L"Arrange X=+Inf", true, inf, 0, 50, 40 },
            { L"Arrange X=-Inf", true, -inf, 0, 50, 40 },
            { L"Arrange Y=+Inf", true, 0, inf, 50, 40 },
            { L"Arrange Y=-Inf", true, 0, -inf, 50, 40 },
            { L"Arrange X=NaN", true, nan, 0, 50, 40 },
            { L"Arrange Y=NaN", true, 0, nan, 50, 40 },
        };

        for (const auto& testCase : layoutCases)
        {
            TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"%s fails with E_FAIL and makes the element the layout exception element.", testCase.name);
                VERIFY_IS_NULL(xaml_primitives::LayoutInformation::GetLayoutExceptionElement(TestServices::WindowHelper->CurrentDispatcher));

                HRESULT hr = S_OK;
                if (testCase.isArrange)
                {
                    wf::Rect rect;
                    rect.X = testCase.x;
                    rect.Y = testCase.y;
                    rect.Width = testCase.width;
                    rect.Height = testCase.height;
                    hr = CaptureHResult([&]() { border->Arrange(rect); });
                }
                else
                {
                    wf::Size size;
                    size.Width = testCase.width;
                    size.Height = testCase.height;
                    hr = CaptureHResult([&]() { border->Measure(size); });
                }
                VERIFY_ARE_EQUAL(E_FAIL, hr);
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(border, xaml_primitives::LayoutInformation::GetLayoutExceptionElement(TestServices::WindowHelper->CurrentDispatcher)));
                VERIFY_ARE_EQUAL(desiredSize.Width, border->DesiredSize.Width);
                VERIFY_ARE_EQUAL(desiredSize.Height, border->DesiredSize.Height);
                VERIFY_ARE_EQUAL(renderSize.Width, border->RenderSize.Width);
                VERIFY_ARE_EQUAL(renderSize.Height, border->RenderSize.Height);
            });
        }
        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A valid Measure still succeeds after the rejected calls.");
            border->Measure(wf::Size(100, 100));
            VERIFY_ARE_EQUAL(50.0f, border->DesiredSize.Width);
            VERIFY_ARE_EQUAL(40.0f, border->DesiredSize.Height);

            LOG_OUTPUT(L"AccessKeyScopeOwner rejects a non-element owner and an element that is not an access key scope.");
            auto brush = ref new xaml_media::SolidColorBrush();
            auto notAScope = ref new xaml_controls::Border();
            auto scope = ref new xaml_controls::Border();
            scope->IsAccessKeyScope = true;
            auto flyout = ref new xaml_controls::Flyout();

            VERIFY_IS_NULL(border->AccessKeyScopeOwner);
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { border->AccessKeyScopeOwner = brush; }));
            VERIFY_IS_NULL(border->AccessKeyScopeOwner);
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { border->AccessKeyScopeOwner = notAScope; }));
            VERIFY_IS_NULL(border->AccessKeyScopeOwner);

            LOG_OUTPUT(L"AccessKeyScopeOwner accepts a scope element and a flyout, and keeps the owner when a later value is rejected.");
            border->AccessKeyScopeOwner = scope;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(scope, border->AccessKeyScopeOwner));
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureHResult([&]() { border->AccessKeyScopeOwner = brush; }));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(scope, border->AccessKeyScopeOwner));
            border->AccessKeyScopeOwner = flyout;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(flyout, border->AccessKeyScopeOwner));
            border->AccessKeyScopeOwner = nullptr;
            VERIFY_IS_NULL(border->AccessKeyScopeOwner);

            LOG_OUTPUT(L"XamlRoot cannot be changed once set; assigning the same XamlRoot is allowed.");
            auto xamlRoot = border->XamlRoot;
            VERIFY_IS_NOT_NULL(xamlRoot);
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CaptureHResult([&]() { border->XamlRoot = nullptr; }));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xamlRoot, border->XamlRoot));
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { border->XamlRoot = xamlRoot; }));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xamlRoot, border->XamlRoot));

            auto detached = ref new xaml_controls::Border();
            VERIFY_IS_NULL(detached->XamlRoot);
            detached->XamlRoot = xamlRoot;
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xamlRoot, detached->XamlRoot));
            VERIFY_ARE_EQUAL(E_UNEXPECTED, CaptureHResult([&]() { detached->XamlRoot = nullptr; }));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(xamlRoot, detached->XamlRoot));
        });
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyCreatePeerForElementPropagatesOverrideFailure()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        PeerFailureControl^ control = nullptr;

        RunOnUIThread([&]()
        {
            control = ref new PeerFailureControl();
            control->Width = 40;
            control->Height = 40;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(control);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, control->CreateCallCount);
            if (control->CreateCallCount != 0)
            {
                return;
            }

            LOG_OUTPUT(L"A throwing OnCreateAutomationPeer makes CreatePeerForElement and FromElement fail with E_FAIL.");
            control->FailPeerCreation = true;
            VERIFY_ARE_EQUAL(E_FAIL, CaptureHResult([&]() { xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control); }));
            VERIFY_ARE_EQUAL(1, control->CreateCallCount);

            LOG_OUTPUT(L"The failure is not cached: the next request calls the override again.");
            VERIFY_ARE_EQUAL(E_FAIL, CaptureHResult([&]() { xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(control); }));
            VERIFY_ARE_EQUAL(2, control->CreateCallCount);

            LOG_OUTPUT(L"Once the override succeeds, its peer is returned and cached.");
            control->FailPeerCreation = false;
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control);
            VERIFY_IS_NOT_NULL(peer);
            VERIFY_ARE_EQUAL(3, control->CreateCallCount);
            auto elementPeer = dynamic_cast<xaml_automation_peers::FrameworkElementAutomationPeer^>(peer);
            VERIFY_IS_NOT_NULL(elementPeer);
            if (elementPeer)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(control, elementPeer->Owner));
            }

            auto cachedPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(control);
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, cachedPeer));
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(peer, xaml_automation_peers::FrameworkElementAutomationPeer::FromElement(control)));
            VERIFY_ARE_EQUAL(3, control->CreateCallCount);
        });
    }

} } } } } }
