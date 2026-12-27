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

    struct GestureCounts
    {
        int pressed = 0;
        int tapped = 0;
        int doubleTapped = 0;
        int rightTapped = 0;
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

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyManipulationModeFromResourceAndInvalidValues()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        unsigned int fromResource = 0;
        HRESULT stringResult = S_OK;
        HRESULT brushResult = S_OK;
        unsigned int afterString = 0;
        unsigned int afterBrush = 0;
        unsigned int afterBoxedEnum = 0;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <Grid.Resources><ManipulationModes x:Key='mode'>TranslateX</ManipulationModes></Grid.Resources>"
                L"  <Border x:Name='target' ManipulationMode='{StaticResource mode}'/>"
                L"</Grid>"));
            fromResource = static_cast<unsigned int>(safe_cast<xaml_controls::Border^>(root->FindName(L"target"))->ManipulationMode);

            // ManipulationMode accepts only ManipulationModes values: a string or an object value is rejected and not stored.
            auto border = ref new xaml_controls::Border();
            border->ManipulationMode = xaml_input::ManipulationModes::TranslateY;
            stringResult = CaptureHResult([&]() { border->SetValue(xaml::UIElement::ManipulationModeProperty, ref new Platform::String(L"TranslateX")); });
            afterString = static_cast<unsigned int>(border->ManipulationMode);
            brushResult = CaptureHResult([&]() { border->SetValue(xaml::UIElement::ManipulationModeProperty, ref new xaml_media::SolidColorBrush()); });
            afterBrush = static_cast<unsigned int>(border->ManipulationMode);
            border->SetValue(xaml::UIElement::ManipulationModeProperty, xaml_input::ManipulationModes::TranslateX);
            afterBoxedEnum = static_cast<unsigned int>(border->ManipulationMode);
        });

        LOG_OUTPUT(L"From a ManipulationModes resource: %u; string value: 0x%08x -> %u; brush value: 0x%08x -> %u; boxed ManipulationModes value: %u.",
            fromResource, stringResult, afterString, brushResult, afterBrush, afterBoxedEnum);
        const auto translateX = static_cast<unsigned int>(xaml_input::ManipulationModes::TranslateX);
        const auto translateY = static_cast<unsigned int>(xaml_input::ManipulationModes::TranslateY);
        VERIFY_ARE_EQUAL(translateX, fromResource);
        VERIFY_ARE_EQUAL(E_INVALIDARG, stringResult);
        VERIFY_ARE_EQUAL(translateY, afterString);
        VERIFY_ARE_EQUAL(E_INVALIDARG, brushResult);
        VERIFY_ARE_EQUAL(translateY, afterBrush);
        VERIFY_ARE_EQUAL(translateX, afterBoxedEnum);

        // System can be combined with translation or with scaling flags, but not with both: a {StaticResource}
        // ManipulationModes value System,TranslateX,Scale fails the markup load, while System,Scale is accepted.
        HRESULT invalidResourceResult = S_OK;
        HRESULT validResourceResult = E_FAIL;
        unsigned int fromValidResource = 0;
        RunOnUIThread([&]()
        {
            auto loadWithModeResource = [](Platform::String^ mode)
            {
                return safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                    ref new Platform::String(
                    L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Grid.Resources><ManipulationModes x:Key='mode'>") + mode + L"</ManipulationModes></Grid.Resources>"
                    L"  <Border x:Name='target' ManipulationMode='{StaticResource mode}'/>"
                    L"</Grid>"));
            };
            invalidResourceResult = CaptureHResult([&]() { loadWithModeResource(L"System,TranslateX,Scale"); });
            validResourceResult = CaptureHResult([&]()
            {
                auto root = loadWithModeResource(L"System,Scale");
                fromValidResource = static_cast<unsigned int>(safe_cast<xaml_controls::Border^>(root->FindName(L"target"))->ManipulationMode);
            });
        });

        LOG_OUTPUT(L"System,TranslateX,Scale resource: 0x%08x; System,Scale resource: 0x%08x -> %u.", invalidResourceResult, validResourceResult, fromValidResource);
        const HRESULT xamlParseFailed = static_cast<HRESULT>(0x802B000A); // E_XAMLPARSEFAILED (no test-visible symbol)
        VERIFY_ARE_EQUAL(xamlParseFailed, invalidResourceResult);
        VERIFY_ARE_EQUAL(S_OK, validResourceResult);
        VERIFY_ARE_EQUAL(static_cast<unsigned int>(xaml_input::ManipulationModes::System | xaml_input::ManipulationModes::Scale), fromValidResource);
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyDisablingAllGesturesDestroysInteractionEngine()
    {
        TestCleanupWrapper cleanup;

        auto counts = std::make_shared<GestureCounts>();
        xaml_controls::Border^ border = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { border = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            border = ref new xaml_controls::Border();
            border->Width = 200;
            border->Height = 200;
            border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            border->VerticalAlignment = xaml::VerticalAlignment::Top;
            border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
            border->PointerPressed += ref new xaml_input::PointerEventHandler([counts](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++counts->pressed; });
            border->Tapped += ref new xaml_input::TappedEventHandler([counts](Platform::Object^, xaml_input::TappedRoutedEventArgs^) { ++counts->tapped; });
            border->DoubleTapped += ref new xaml_input::DoubleTappedEventHandler([counts](Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^) { ++counts->doubleTapped; });
            border->RightTapped += ref new xaml_input::RightTappedEventHandler([counts](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^) { ++counts->rightTapped; });
            TestServices::WindowHelper->WindowContent = border;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Polls (bounded) until the counts satisfy the condition, and returns the last counts read.
        auto waitForCounts = [&](std::function<bool(const GestureCounts&)> condition, int maxAttempts = 40)
        {
            GestureCounts current;
            for (int attempt = 0; attempt < maxAttempts; ++attempt)
            {
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { current = *counts; });
                if (condition(current))
                {
                    break;
                }
            }
            LOG_OUTPUT(L"PointerPressed=%d Tapped=%d DoubleTapped=%d RightTapped=%d.", current.pressed, current.tapped, current.doubleTapped, current.rightTapped);
            return current;
        };

        LOG_OUTPUT(L"Control: with the default gesture settings a click raises PointerPressed and Tapped.");
        TestServices::InputHelper->LeftMouseClick(border);
        auto current = waitForCounts([](const GestureCounts& c) { return c.tapped >= 1; });
        VERIFY_ARE_EQUAL(1, current.pressed);
        VERIFY_ARE_EQUAL(1, current.tapped);
        VERIFY_ARE_EQUAL(0, current.doubleTapped);
        VERIFY_ARE_EQUAL(0, current.rightTapped);

        LOG_OUTPUT(L"With every gesture disabled, left and right clicks raise only PointerPressed.");
        RunOnUIThread([&]()
        {
            border->IsTapEnabled = false;
            border->IsDoubleTapEnabled = false;
            border->IsRightTapEnabled = false;
            border->IsHoldingEnabled = false;
            border->ManipulationMode = xaml_input::ManipulationModes::System;
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(border);
        TestServices::InputHelper->ClickMouseButton(test_infra::MouseButton::Right, border);
        current = waitForCounts([](const GestureCounts& c) { return c.pressed >= 3; });
        // Let any gesture recognition of the two clicks finish before checking that nothing else was raised.
        current = waitForCounts([](const GestureCounts&) { return false; }, 3);
        VERIFY_ARE_EQUAL(3, current.pressed);
        VERIFY_ARE_EQUAL(1, current.tapped);
        VERIFY_ARE_EQUAL(0, current.doubleTapped);
        VERIFY_ARE_EQUAL(0, current.rightTapped);

        LOG_OUTPUT(L"After re-enabling IsTapEnabled, the next click raises exactly one Tapped.");
        RunOnUIThread([&]() { border->IsTapEnabled = true; });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(border);
        current = waitForCounts([](const GestureCounts& c) { return c.tapped >= 2; });
        VERIFY_ARE_EQUAL(4, current.pressed);
        VERIFY_ARE_EQUAL(2, current.tapped);
        VERIFY_ARE_EQUAL(0, current.doubleTapped);
        VERIFY_ARE_EQUAL(0, current.rightTapped);
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyContextFlyoutEntersAndLeavesWithOwnerWhenNotDeferred()
    {
        TestCleanupWrapper cleanup;

        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();
        xaml_controls::Grid^ root = nullptr;
        xaml_controls::Border^ owner = nullptr;
        xaml_controls::MenuFlyout^ flyout = nullptr;
        xaml_controls::MenuFlyoutItem^ item = nullptr;
        bool isDeferred = true;
        // Closes the flyout (if a failed step left it open) and releases the objects on the UI thread on every path.
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    try
                    {
                        if (flyout && flyout->IsOpen)
                        {
                            flyout->Hide();
                        }
                    }
                    catch (...) {}
                    item = nullptr;
                    flyout = nullptr;
                    owner = nullptr;
                    root = nullptr;
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...) {}
        });

        RunOnUIThread([&]()
        {
            // The test data turns off both DeferContextFlyoutInit and PerfOptIn (which would also defer the
            // initialization); only the optional change can be read back publicly.
            isDeferred = xaml_settings::XamlOptionalChanges::IsChangeEnabled(xaml_settings::XamlChangeId::DeferContextFlyoutInit);
            owner = safe_cast<xaml_controls::Border^>(xaml_markup::XamlReader::Load(
                L"<Border xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' Width='100' Height='100' Background='Red'>"
                L"  <Border.ContextFlyout><MenuFlyout><MenuFlyoutItem x:Name='flyoutItem' Text='Item'/></MenuFlyout></Border.ContextFlyout>"
                L"</Border>"));
            item = safe_cast<xaml_controls::MenuFlyoutItem^>(owner->FindName(L"flyoutItem"));
            flyout = safe_cast<xaml_controls::MenuFlyout^>(owner->ContextFlyout);
            flyout->Opened += ref new wf::EventHandler<Platform::Object^>([openedEvent](Platform::Object^, Platform::Object^) { openedEvent->Set(); });
            flyout->Closed += ref new wf::EventHandler<Platform::Object^>([closedEvent](Platform::Object^, Platform::Object^) { closedEvent->Set(); });
            root = ref new xaml_controls::Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(isDeferred);

        // The owner enters, leaves and re-enters the live tree; with deferral off its ContextFlyout enters and leaves with it.
        for (const wchar_t* step : { L"enters", L"leaves", L"re-enters" })
        {
            LOG_OUTPUT(L"Owner %s the live tree.", step);
            RunOnUIThread([&]()
            {
                if (root->Children->Size == 0)
                {
                    root->Children->Append(owner);
                }
                else
                {
                    root->Children->Clear();
                }
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        LOG_OUTPUT(L"After leaving and re-entering with its owner, the ContextFlyout opens at the owner and closes.");
        RunOnUIThread([&]() { flyout->ShowAt(owner); });
        openedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        bool isOpen = false;
        bool itemLoaded = false;
        RunOnUIThread([&]()
        {
            isOpen = flyout->IsOpen;
            itemLoaded = item->IsLoaded;
            flyout->Hide();
        });
        closedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        bool isOpenAfterHide = true;
        RunOnUIThread([&]() { isOpenAfterHide = flyout->IsOpen; });
        VERIFY_IS_TRUE(isOpen);
        VERIFY_IS_TRUE(itemLoaded);
        VERIFY_IS_FALSE(isOpenAfterHide);
    }

    void UIElementOverrideAndPrivateApiIntegrationTests::VerifyInfiniteDesiredSizeFailsMeasure()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // An infinite MinWidth or MinHeight makes the desired size infinite unless a finite available size clips it.
        const float inf = std::numeric_limits<float>::infinity();
        struct MeasureCase { const wchar_t* name; float minWidth; float minHeight; wf::Size available; HRESULT expectedResult; float expectedWidth; float expectedHeight; };
        const MeasureCase cases[] =
        {
            { L"MinWidth=Inf, infinite available size", inf, 0, wf::Size(inf, inf), E_UNEXPECTED, 0, 0 },
            { L"MinHeight=Inf, infinite available size", 0, inf, wf::Size(inf, inf), E_UNEXPECTED, 0, 0 },
            { L"MinWidth=Inf clipped to the finite available width", inf, 0, wf::Size(100, 100), S_OK, 100, 10 },
            { L"Finite size, infinite available size", 0, 0, wf::Size(inf, inf), S_OK, 30, 10 },
        };
        std::vector<std::pair<HRESULT, wf::Size>> results;
        HRESULT setMinResult = S_OK;

        RunOnUIThread([&]()
        {
            auto border = ref new xaml_controls::Border();
            border->Width = 30;
            border->Height = 10;
            for (const auto& testCase : cases)
            {
                const HRESULT setResult = CaptureHResult([&]()
                {
                    border->MinWidth = testCase.minWidth;
                    border->MinHeight = testCase.minHeight;
                });
                if (FAILED(setResult))
                {
                    setMinResult = setResult;
                }
                border->InvalidateMeasure();
                const HRESULT hr = CaptureHResult([&]() { border->Measure(testCase.available); });
                results.emplace_back(hr, border->DesiredSize);
            }
        });

        VERIFY_ARE_EQUAL(S_OK, setMinResult);
        VERIFY_ARE_EQUAL(ARRAYSIZE(cases), results.size());
        for (size_t i = 0; i < results.size() && i < ARRAYSIZE(cases); ++i)
        {
            LOG_OUTPUT(L"%s: Measure returned 0x%08x, DesiredSize=(%f, %f).", cases[i].name, results[i].first, results[i].second.Width, results[i].second.Height);
            VERIFY_ARE_EQUAL(cases[i].expectedResult, results[i].first);
            if (cases[i].expectedResult == S_OK)
            {
                VERIFY_ARE_EQUAL(cases[i].expectedWidth, results[i].second.Width);
                VERIFY_ARE_EQUAL(cases[i].expectedHeight, results[i].second.Height);
            }
        }

        // An Image without a source has no natural size, so its measure override falls back to the specified size and treats
        // an infinite specified size (only an infinite MinWidth/MinHeight) as 0; layout then clips the infinite minimum to the
        // available size, as for the Border above.
        bool imageLaidOut = false;
        wf::Size imageDesiredSize(0, 0);
        xaml_controls::Grid^ imageHost = nullptr;
        xaml_controls::Image^ image = nullptr;
        auto releaseImage = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { image = nullptr; imageHost = nullptr; }); } catch (...) {}
        });
        RunOnUIThread([&]()
        {
            imageHost = ref new xaml_controls::Grid();
            imageHost->Width = 100;
            imageHost->Height = 60;
            imageHost->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            imageHost->VerticalAlignment = xaml::VerticalAlignment::Top;
            image = ref new xaml_controls::Image();
            image->MinWidth = inf;
            image->MinHeight = inf;
            imageHost->Children->Append(image);
            TestServices::WindowHelper->WindowContent = imageHost;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            imageLaidOut = image->IsLoaded;
            imageDesiredSize = image->DesiredSize;
        });
        LOG_OUTPUT(L"Source-less Image with infinite MinWidth/MinHeight in a 100x60 Grid: loaded %d, DesiredSize (%f, %f).",
            imageLaidOut, imageDesiredSize.Width, imageDesiredSize.Height);
        VERIFY_IS_TRUE(imageLaidOut);
        VERIFY_ARE_EQUAL(100.0f, imageDesiredSize.Width);
        VERIFY_ARE_EQUAL(60.0f, imageDesiredSize.Height);
    }

} } } } } }
