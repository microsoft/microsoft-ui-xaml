// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlIslandRootHostingIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <FlyoutHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <IslandCoreTestHelpers.h>
#include <Microsoft.UI.Xaml.h>
#include <BackButtonIntegration.h>
#include <wrl/client.h>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace IslandCoreTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    namespace
    {
        xaml_controls::Border^ MakeBorder(double width, double height)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            border->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Green);
            return border;
        }

        // Counts an element's Loaded events; the handler owns its counter, so it may outlive the test safely.
        std::shared_ptr<int> CountLoaded(xaml::FrameworkElement^ element)
        {
            auto count = std::make_shared<int>(0);
            element->Loaded += ref new xaml::RoutedEventHandler([count](Platform::Object^, xaml::RoutedEventArgs^) { ++*count; });
            return count;
        }

        struct ScreenPoint
        {
            wf::Point offset;
            wf::Point target;
            float scale;
        };

        ScreenPoint ReadScreenPoint(xaml::UIElement^ element, wf::Point point)
        {
            ScreenPoint result = {};
            RunOnUIThread([&]()
            {
                const auto screenPoint = ReadIslandScreenPoint(element, point);
                result.offset = screenPoint.offset;
                result.target = screenPoint.target;
                result.scale = static_cast<float>(element->XamlRoot->RasterizationScale);
            });
            LOG_OUTPUT(L"screenOffset=(%.1f,%.1f) target=(%.1f,%.1f) scale=%.2f", result.offset.X, result.offset.Y, result.target.X, result.target.Y, result.scale);
            return result;
        }

        struct PopupWindowState
        {
            bool constrained = true;
            HWND hwnd = nullptr;
            bool visible = false;
            RECT rect = {};
        };

        // UI thread only.
        PopupWindowState ReadPopupWindow(xaml_primitives::Popup^ popup)
        {
            PopupWindowState state;
            state.constrained = popup->IsConstrainedToRootBounds;
            state.hwnd = reinterpret_cast<HWND>(TestServices::WindowHelper->Popup_GetWindow(popup));
            if (state.hwnd)
            {
                state.visible = !!::IsWindowVisible(state.hwnd);
                ::GetWindowRect(state.hwnd, &state.rect);
            }
            LOG_OUTPUT(L"popup constrained=%d hwnd=%p visible=%d rect=(%ld,%ld,%ld,%ld)", state.constrained, state.hwnd, state.visible,
                state.rect.left, state.rect.top, state.rect.right, state.rect.bottom);
            return state;
        }

        // The window of the test (A) and a second one on the same thread (B), each with a button in a panel.
        struct TwoWindows
        {
            xaml_controls::StackPanel^ panelA;
            xaml_controls::Button^ buttonA;
            xaml_controls::StackPanel^ panelB;
            xaml_controls::Button^ buttonB;
            IslandHost hostB;

            TwoWindows()
            {
                LoadMainWindowContent([&]() -> xaml::UIElement^
                {
                    panelA = ref new xaml_controls::StackPanel();
                    buttonA = ref new xaml_controls::Button();
                    buttonA->Content = "window A";
                    panelA->Children->Append(buttonA);
                    return panelA;
                });
                RunOnUIThread([&]()
                {
                    panelB = ref new xaml_controls::StackPanel();
                    buttonB = ref new xaml_controls::Button();
                    buttonB->Content = "window B";
                    panelB->Children->Append(buttonB);
                    const auto originA = ReadIslandScreenPoint(panelA, wf::Point(0, 0)).offset;
                    OpenIslandHost(hostB, static_cast<int>(originA.X) + 300, static_cast<int>(originA.Y) + 100, 400, 300, panelB);
                });
                TestServices::WindowHelper->WaitForIdle();
            }

            ~TwoWindows()
            {
                CloseIslandHostNoThrow(hostB);
                auto release = ReleaseOnUIThreadNoThrow([this]() { panelA = nullptr; buttonA = nullptr; panelB = nullptr; buttonB = nullptr; });
            }
        };

        xaml_controls::Flyout^ CreateFlyout()
        {
            return FlyoutHelper::CreateDefaultFlyout(xaml_primitives::FlyoutPlacementMode::Bottom);
        }

        void VerifyIsOpenOnlyInWindowOf(
            xaml::UIElement^ element,
            xaml_primitives::FlyoutBase^ flyout,
            xaml::UIElement^ elementInOtherWindow,
            unsigned int expectedPopups = 1)
        {
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(flyout->IsOpen);
                VERIFY_IS_TRUE(SameObject(flyout->XamlRoot, element->XamlRoot), L"The flyout belongs to the window that it's shown in.");
                VERIFY_ARE_EQUAL(expectedPopups, xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(element->XamlRoot)->Size);
                VERIFY_ARE_EQUAL(0u, xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(elementInOtherWindow->XamlRoot)->Size);
            });
        }

        // Shows the flyout and waits until it's open.
        void ShowFlyout(xaml_primitives::FlyoutBase^ flyout, const std::function<void()>& show)
        {
            Event openedEvent;
            auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
            openedRegistration.Attach(flyout, [&]() { openedEvent.Set(); });

            HRESULT result = S_OK;
            RunOnUIThread([&]() { result = CaptureHResult(show); });
            VERIFY_ARE_EQUAL(S_OK, result, L"A closed flyout can be shown in the window of its target.");
            openedEvent.WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        void VerifyOpensInWindowOf(xaml::FrameworkElement^ target, xaml_primitives::FlyoutBase^ flyout, xaml::UIElement^ elementInOtherWindow)
        {
            ShowFlyout(flyout, [&]() { flyout->ShowAt(target); });
            VerifyIsOpenOnlyInWindowOf(target, flyout, elementInOtherWindow);
        }

        // Closes the popup like a light dismiss does, without a call to Hide().
        void CloseByLightDismiss(xaml_primitives::FlyoutBase^ flyout, xaml::UIElement^ elementInWindow)
        {
            Event closedEvent;
            auto closedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);
            closedRegistration.Attach(flyout, [&]() { closedEvent.Set(); });
            RunOnUIThread([&]() { xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(elementInWindow->XamlRoot)->GetAt(0)->IsOpen = false; });
            closedEvent.WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        void VerifyPassesInputToWindowOf(xaml::UIElement^ element, xaml_primitives::FlyoutBase^ flyout)
        {
            RunOnUIThread([&]()
            {
                auto passThroughElement = dynamic_cast<xaml::UIElement^>(flyout->OverlayInputPassThroughElement);
                VERIFY_IS_TRUE(passThroughElement && SameObject(passThroughElement->XamlRoot, element->XamlRoot));
            });
        }
    }

    ref class BackdropConnectionRecorder : public xaml_media::SystemBackdrop
    {
    public:
        void OnTargetConnected(Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^ target, xaml::XamlRoot^ xamlRoot) override
        {
            __super::OnTargetConnected(target, xamlRoot);
            m_connectedRoots.push_back(xamlRoot);
        }

        void OnTargetDisconnected(Microsoft::UI::Composition::ICompositionSupportsSystemBackdrop^ target) override
        {
            __super::OnTargetDisconnected(target);
            ++m_disconnectedCount;
        }

    internal:
        std::vector<xaml::XamlRoot^> m_connectedRoots;
        size_t m_disconnectedCount = 0;
    };

    bool XamlIslandRootHostingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool XamlIslandRootHostingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool XamlIslandRootHostingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void XamlIslandRootHostingIntegrationTests::VerifyGetIslandFromElementResolvesOwningIsland()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ panelA = nullptr;
        xaml_controls::Button^ buttonA = nullptr;
        auto releaseMainContent = ReleaseOnUIThreadNoThrow([&]() { buttonA = nullptr; panelA = nullptr; });
        LoadMainWindowContent([&]()
        {
            panelA = ref new xaml_controls::StackPanel();
            buttonA = ref new xaml_controls::Button();
            panelA->Children->Append(buttonA);
            return panelA;
        });

        IslandHost host;
        xaml_hosting::XamlIslandRoot^ rawIsland = nullptr;
        auto closeAll = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (rawIsland)
                    {
                        try
                        {
                            rawIsland->Content = nullptr;
                            dynamic_cast<xaml::IFrameworkApplicationPrivate^>(xaml::Application::Current)->RemoveIsland(rawIsland);
                        }
                        catch (...)
                        {
                            LOG_OUTPUT(L"Cleanup: removing the owner-less island failed.");
                        }
                        rawIsland = nullptr;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the owner-less island failed.");
            }
            CloseIslandHostNoThrow(host);
        });

        xaml_controls::Grid^ gridB = nullptr;
        xaml_controls::Button^ buttonB = nullptr;
        auto releaseIslandContent = ReleaseOnUIThreadNoThrow([&]() { buttonB = nullptr; gridB = nullptr; });
        RunOnUIThread([&]()
        {
            gridB = ref new xaml_controls::Grid();
            buttonB = ref new xaml_controls::Button();
            gridB->Children->Append(buttonB);
            OpenIslandHost(host, 40, 40, 300, 200, gridB);
        });
        VERIFY_IS_TRUE(host.initialized);
        TestServices::WindowHelper->WaitForIdle();

        xaml_hosting::XamlIslandRoot^ islandA = nullptr;
        xaml_hosting::XamlIslandRoot^ islandFromPanelA = nullptr;
        xaml_hosting::XamlIslandRoot^ islandB = nullptr;
        xaml_hosting::XamlIslandRoot^ islandFromGridB = nullptr;
        auto releaseElements = ReleaseOnUIThreadNoThrow([&]()
        {
            islandA = nullptr;
            islandFromPanelA = nullptr;
            islandB = nullptr;
            islandFromGridB = nullptr;
        });
        bool detachedResolvesToNull = false;
        HRESULT nullElementHr = S_OK;
        bool contentIsGridB = false;
        std::wstring className;
        HRESULT classNameHr = E_PENDING;
        IidReport instanceIids, factoryIids;
        HRESULT factoryHr = E_FAIL;
        {
            DisableErrorReportingScopeGuard expectedErrors;
            RunOnUIThread([&]()
            {
                islandA = xaml_hosting::XamlIslandRoot::GetIslandFromElement(buttonA);
                islandFromPanelA = xaml_hosting::XamlIslandRoot::GetIslandFromElement(panelA);
                islandB = xaml_hosting::XamlIslandRoot::GetIslandFromElement(buttonB);
                islandFromGridB = xaml_hosting::XamlIslandRoot::GetIslandFromElement(gridB);
                detachedResolvesToNull = xaml_hosting::XamlIslandRoot::GetIslandFromElement(ref new xaml_controls::Button()) == nullptr;
                nullElementHr = CaptureHResult([]() { xaml_hosting::XamlIslandRoot::GetIslandFromElement(nullptr); });

                if (islandB)
                {
                    contentIsGridB = SameObject(islandB->Content, gridB);
                    auto inspectable = reinterpret_cast<IInspectable*>(islandB);
                    classNameHr = ReadRuntimeClassName(inspectable, &className);
                    instanceIids = ReadIids(inspectable);
                }

                Microsoft::WRL::ComPtr<IInspectable> factory;
                factoryHr = ::RoGetActivationFactory(Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Hosting.XamlIslandRoot").Get(),
                    __uuidof(IInspectable), reinterpret_cast<void**>(factory.GetAddressOf()));
                if (SUCCEEDED(factoryHr))
                {
                    factoryIids = ReadIids(factory.Get());
                }
            });
        }

        VERIFY_IS_NOT_NULL(islandA);
        VERIFY_IS_TRUE(SameObject(islandA, islandFromPanelA));
        VERIFY_IS_NOT_NULL(islandB);
        VERIFY_IS_FALSE(SameObject(islandA, islandB));
        VERIFY_IS_TRUE(SameObject(islandB, islandFromGridB));
        VERIFY_IS_TRUE(contentIsGridB);
        VERIFY_IS_TRUE(detachedResolvesToNull);
        VERIFY_ARE_EQUAL(E_INVALIDARG, nullElementHr);

        VERIFY_SUCCEEDED(classNameHr);
        VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Hosting.XamlIslandRoot"), className);
        VERIFY_SUCCEEDED(instanceIids.hr);
        LOG_OUTPUT(L"Instance GetIids: %u, factory GetIids: %u.", static_cast<unsigned>(instanceIids.iids.size()), static_cast<unsigned>(factoryIids.iids.size()));
        VERIFY_IS_TRUE(instanceIids.Contains(__uuidof(ABI::Microsoft::UI::Xaml::IUIElement)));
        VERIFY_IS_TRUE(instanceIids.Contains(__uuidof(ABI::Microsoft::UI::Xaml::IFrameworkElement)));
        VERIFY_IS_TRUE(instanceIids.Contains(__uuidof(ABI::Microsoft::UI::Xaml::IDependencyObject)));
        VERIFY_ARE_EQUAL(0, instanceIids.failedQIs);
        VERIFY_SUCCEEDED(factoryHr);
        VERIFY_SUCCEEDED(factoryIids.hr);
        VERIFY_IS_GREATER_THAN(factoryIids.iids.size(), static_cast<size_t>(0));
        VERIFY_ARE_EQUAL(0, factoryIids.failedQIs);

        LOG_OUTPUT(L"An owner-less island created by the application resolves its own content.");
        xaml_controls::Button^ buttonC = nullptr;
        auto releaseButtonC = ReleaseOnUIThreadNoThrow([&]() { buttonC = nullptr; });
        std::shared_ptr<int> loadedC;
        bool rawIslandResolvesItself = false;
        HRESULT nullOwnerHr = S_OK;
        {
            DisableErrorReportingScopeGuard expectedErrors;
            RunOnUIThread([&]()
            {
                auto app = dynamic_cast<xaml::IFrameworkApplicationPrivate^>(xaml::Application::Current);
                // An island tied to an owner needs that owner.
                nullOwnerHr = CaptureHResult([&]() { app->CreateIslandRootWithContentBridge(nullptr, nullptr); });
                rawIsland = app->CreateIslandRoot();
                if (!rawIsland)
                {
                    return;
                }
                rawIslandResolvesItself = SameObject(xaml_hosting::XamlIslandRoot::GetIslandFromElement(rawIsland), rawIsland);
                buttonC = ref new xaml_controls::Button();
                loadedC = CountLoaded(buttonC);
                rawIsland->Content = buttonC;
            });
        }
        VERIFY_ARE_EQUAL(E_INVALIDARG, nullOwnerHr);
        VERIFY_IS_NOT_NULL(rawIsland);
        VERIFY_IS_NOT_NULL(buttonC);
        TestServices::WindowHelper->WaitForIdle();

        xaml_hosting::XamlIslandRoot^ islandC = nullptr;
        auto releaseC = ReleaseOnUIThreadNoThrow([&]()
        {
            islandC = nullptr;
        });
        bool distinctRoot = false;
        RunOnUIThread([&]()
        {
            islandC = xaml_hosting::XamlIslandRoot::GetIslandFromElement(buttonC);
            distinctRoot = buttonC->XamlRoot != nullptr && !SameObject(buttonC->XamlRoot, buttonA->XamlRoot)
                && !SameObject(buttonC->XamlRoot, buttonB->XamlRoot);
        });
        VERIFY_IS_TRUE(rawIslandResolvesItself);
        VERIFY_IS_TRUE(SameObject(islandC, rawIsland));
        VERIFY_IS_FALSE(SameObject(islandC, islandA));
        VERIFY_IS_FALSE(SameObject(islandC, islandB));
        VERIFY_ARE_EQUAL(1, *loadedC);
        VERIFY_IS_TRUE(distinctRoot);
    }

    void XamlIslandRootHostingIntegrationTests::VerifyScreenOffsetOverrideMovesIslandScreenOrigin()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ mainButton = nullptr;
        auto releaseMainButton = ReleaseOnUIThreadNoThrow([&]() { mainButton = nullptr; });
        LoadMainWindowContent([&]()
        {
            auto root = ref new xaml_controls::Grid();
            mainButton = ref new xaml_controls::Button();
            root->Children->Append(mainButton);
            return root;
        });

        // The override can never be cleared, so it is only applied to this dedicated island.
        IslandHost host;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_hosting::XamlIslandRoot^ island = nullptr;
        auto closeAll = wil::scope_exit([&]()
        {
            CloseIslandHostNoThrow(host, { popup });
            try { RunOnUIThread([&]() { popup = nullptr; }); } catch (...) { LOG_OUTPUT(L"Cleanup: releasing the popup failed."); }
        });
        auto releaseIsland = ReleaseOnUIThreadNoThrow([&]() { island = nullptr; });

        xaml_controls::Grid^ islandRoot = nullptr;
        xaml_controls::Button^ islandButton = nullptr;
        auto releaseIslandContent = ReleaseOnUIThreadNoThrow([&]() { islandButton = nullptr; islandRoot = nullptr; });
        RunOnUIThread([&]()
        {
            islandRoot = ref new xaml_controls::Grid();
            islandButton = ref new xaml_controls::Button();
            islandButton->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            islandButton->VerticalAlignment = xaml::VerticalAlignment::Top;
            islandRoot->Children->Append(islandButton);
            OpenIslandHost(host, 40, 40, 320, 240, islandRoot);
        });
        VERIFY_IS_TRUE(host.initialized);
        TestServices::WindowHelper->WaitForIdle();

        POINT hostOrigin = {};
        RunOnUIThread([&]() { ::ClientToScreen(host.hwnd, &hostOrigin); });
        const wf::Point target = { 10, 20 };
        const auto islandBefore = ReadScreenPoint(islandButton, target);
        const auto mainBefore = ReadScreenPoint(mainButton, target);
        // Precondition: without an override the island origin is its host window's client origin.
        VERIFY_ARE_EQUAL(static_cast<float>(hostOrigin.x), islandBefore.offset.X);
        VERIFY_ARE_EQUAL(static_cast<float>(hostOrigin.y), islandBefore.offset.Y);

        auto openAndReadPopup = [&]()
        {
            RunOnUIThread([&]() { popup->IsOpen = true; });
            TestServices::WindowHelper->WaitForIdle();
            PopupWindowState state;
            RunOnUIThread([&]()
            {
                state = ReadPopupWindow(popup);
                popup->IsOpen = false;
            });
            TestServices::WindowHelper->WaitForIdle();
            return state;
        };

        RunOnUIThread([&]()
        {
            popup = ref new xaml_primitives::Popup();
            popup->XamlRoot = islandRoot->XamlRoot;
            popup->ShouldConstrainToRootBounds = false;
            popup->HorizontalOffset = 10;
            popup->VerticalOffset = 20;
            popup->Child = MakeBorder(50, 40);
        });
        const auto popupBefore = openAndReadPopup();
        VERIFY_IS_FALSE(popupBefore.constrained);
        VERIFY_IS_NOT_NULL(popupBefore.hwnd);
        VERIFY_IS_TRUE(popupBefore.visible);

        LOG_OUTPUT(L"Override the island origin with (300.4, 250.6), far from the real origin.");
        RunOnUIThread([&]() { island = xaml_hosting::XamlIslandRoot::GetIslandFromElement(islandRoot); });
        VERIFY_IS_NOT_NULL(island);
        RunOnUIThread([&]() { island->SetScreenOffsetOverride(wf::Point(300.4f, 250.6f)); });
        const auto islandOverridden = ReadScreenPoint(islandButton, target);
        const auto mainAfterFirst = ReadScreenPoint(mainButton, target);
        // Screen origins are whole pixels, rounded to nearest.
        VERIFY_ARE_EQUAL(300.0f, islandOverridden.offset.X);
        VERIFY_ARE_EQUAL(251.0f, islandOverridden.offset.Y);
        VERIFY_ARE_EQUAL(static_cast<float>(std::lround(300.0f + target.X * islandOverridden.scale)), islandOverridden.target.X);
        VERIFY_ARE_EQUAL(static_cast<float>(std::lround(251.0f + target.Y * islandOverridden.scale)), islandOverridden.target.Y);
        VERIFY_ARE_EQUAL(mainBefore.offset.X, mainAfterFirst.offset.X);
        VERIFY_ARE_EQUAL(mainBefore.offset.Y, mainAfterFirst.offset.Y);
        VERIFY_ARE_EQUAL(mainBefore.target.X, mainAfterFirst.target.X);
        VERIFY_ARE_EQUAL(mainBefore.target.Y, mainAfterFirst.target.Y);

        // A windowed popup of the island moves with the overridden origin; its size does not change.
        const auto popupAfter = openAndReadPopup();
        VERIFY_IS_FALSE(popupAfter.constrained);
        VERIFY_IS_TRUE(popupAfter.visible);
        VERIFY_ARE_EQUAL(300L - hostOrigin.x, popupAfter.rect.left - popupBefore.rect.left);
        VERIFY_ARE_EQUAL(251L - hostOrigin.y, popupAfter.rect.top - popupBefore.rect.top);
        VERIFY_ARE_EQUAL(popupBefore.rect.right - popupBefore.rect.left, popupAfter.rect.right - popupAfter.rect.left);
        VERIFY_ARE_EQUAL(popupBefore.rect.bottom - popupBefore.rect.top, popupAfter.rect.bottom - popupAfter.rect.top);

        LOG_OUTPUT(L"A second override (-30.4, 120.6) replaces the first.");
        RunOnUIThread([&]() { island->SetScreenOffsetOverride(wf::Point(-30.4f, 120.6f)); });
        const auto islandSecond = ReadScreenPoint(islandButton, target);
        const auto mainAfterSecond = ReadScreenPoint(mainButton, target);
        VERIFY_ARE_EQUAL(-30.0f, islandSecond.offset.X);
        VERIFY_ARE_EQUAL(121.0f, islandSecond.offset.Y);
        VERIFY_ARE_EQUAL(mainBefore.offset.X, mainAfterSecond.offset.X);
        VERIFY_ARE_EQUAL(mainBefore.offset.Y, mainAfterSecond.offset.Y);
    }

    void XamlIslandRootHostingIntegrationTests::VerifyXamlRootAssociationRejectsSecondIsland()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ buttonA = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        xaml_controls::TextBlock^ flyoutText = nullptr;
        auto releaseMainContent = ReleaseOnUIThreadNoThrow([&]() { flyoutText = nullptr; flyout = nullptr; buttonA = nullptr; });
        auto opening = std::make_shared<int>(0);
        auto openedEvent = std::make_shared<Event>();
        auto closedEvent = std::make_shared<Event>();
        LoadMainWindowContent([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            buttonA = ref new xaml_controls::Button();
            flyout = ref new xaml_controls::Flyout();
            flyoutText = ref new xaml_controls::TextBlock();
            flyoutText->Text = L"1";
            flyout->Content = flyoutText;
            buttonA->Flyout = flyout;
            panel->Children->Append(buttonA);
            flyout->Opening += ref new wf::EventHandler<Platform::Object^>([opening](Platform::Object^, Platform::Object^) { ++*opening; });
            flyout->Opened += ref new wf::EventHandler<Platform::Object^>([openedEvent](Platform::Object^, Platform::Object^) { openedEvent->Set(); });
            flyout->Closed += ref new wf::EventHandler<Platform::Object^>([closedEvent](Platform::Object^, Platform::Object^) { closedEvent->Set(); });
            return panel;
        });

        IslandHost host;
        xaml_primitives::Popup^ popup = nullptr;
        auto closeAll = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { try { flyout->Hide(); } catch (...) { LOG_OUTPUT(L"Cleanup: hiding the flyout failed."); } });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: hiding the flyout failed.");
            }
            CloseIslandHostNoThrow(host, { popup });
            try { RunOnUIThread([&]() { popup = nullptr; }); } catch (...) { LOG_OUTPUT(L"Cleanup: releasing the popup failed."); }
        });

        xaml_controls::Button^ buttonB = nullptr;
        auto releaseButtonB = ReleaseOnUIThreadNoThrow([&]() { buttonB = nullptr; });
        RunOnUIThread([&]()
        {
            buttonB = ref new xaml_controls::Button();
            OpenIslandHost(host, 40, 40, 300, 200, buttonB);
        });
        VERIFY_IS_TRUE(host.initialized);
        TestServices::WindowHelper->WaitForIdle();

        HRESULT flyoutRootHr = S_OK, showAtHr = S_OK, popupRootHr = S_OK, attachedRootHr = S_OK;
        bool flyoutRootWasA = false, flyoutRootStillA = false, flyoutOpenAfterReject = true, popupRootIsA = false;
        bool attachedRootWasNull = false, attachedRootStillNull = false;
        xaml_controls::Border^ popupChild = nullptr;
        std::shared_ptr<int> popupChildLoaded;
        auto releasePopupChild = ReleaseOnUIThreadNoThrow([&]() { popupChild = nullptr; });
        {
            DisableErrorReportingScopeGuard expectedErrors;
            RunOnUIThread([&]()
            {
                flyoutRootWasA = SameObject(flyout->XamlRoot, buttonA->XamlRoot);
                flyoutRootHr = CaptureHResult([&]() { flyout->XamlRoot = buttonB->XamlRoot; });
                flyoutRootStillA = SameObject(flyout->XamlRoot, buttonA->XamlRoot);
                showAtHr = CaptureHResult([&]() { flyout->ShowAt(buttonB); });
                flyoutOpenAfterReject = flyout->IsOpen;

                auto attached = ref new xaml_controls::Flyout();
                xaml_primitives::FlyoutBase::SetAttachedFlyout(buttonA, attached);
                attachedRootWasNull = attached->XamlRoot == nullptr;
                attachedRootHr = CaptureHResult([&]() { attached->XamlRoot = buttonB->XamlRoot; });
                attachedRootStillNull = attached->XamlRoot == nullptr;

                popup = ref new xaml_primitives::Popup();
                popup->XamlRoot = buttonA->XamlRoot;
                popupRootHr = CaptureHResult([&]() { popup->XamlRoot = buttonB->XamlRoot; });
                popupRootIsA = SameObject(popup->XamlRoot, buttonA->XamlRoot);
                popupChild = MakeBorder(60, 30);
                popupChildLoaded = CountLoaded(popupChild);
                popup->Child = popupChild;
                popup->IsOpen = true;
            });
        }
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"flyoutRootHr=0x%08x showAtHr=0x%08x popupRootHr=0x%08x attachedRootWasNull=%d attachedRootHr=0x%08x",
            static_cast<unsigned>(flyoutRootHr), static_cast<unsigned>(showAtHr), static_cast<unsigned>(popupRootHr),
            attachedRootWasNull, static_cast<unsigned>(attachedRootHr));
        // The never-shown flyout already belongs to button A's island through its owner.
        VERIFY_IS_TRUE(flyoutRootWasA);
        VERIFY_IS_TRUE(FAILED(flyoutRootHr));
        VERIFY_IS_TRUE(flyoutRootStillA);
        VERIFY_ARE_EQUAL(E_INVALIDARG, showAtHr);
        VERIFY_IS_FALSE(flyoutOpenAfterReject);
        VERIFY_ARE_EQUAL(0, *opening);
        VERIFY_IS_FALSE(openedEvent->HasFired());
        // An attached flyout has no island of its own yet; its owner's island still makes another island ambiguous.
        VERIFY_IS_TRUE(attachedRootWasNull);
        VERIFY_IS_TRUE(FAILED(attachedRootHr));
        VERIFY_IS_TRUE(attachedRootStillNull);
        // A UIElement whose XamlRoot is already set rejects any other XamlRoot.
        VERIFY_IS_TRUE(FAILED(popupRootHr));
        VERIFY_IS_TRUE(popupRootIsA);
        VERIFY_IS_NOT_NULL(popupChild);
        VERIFY_IS_NOT_NULL(popupChildLoaded);

        bool popupChildInA = false;
        RunOnUIThread([&]()
        {
            popupChildInA = SameObject(popupChild->XamlRoot, buttonA->XamlRoot);
            popup->IsOpen = false;
        });
        VERIFY_ARE_EQUAL(1, *popupChildLoaded);
        VERIFY_IS_TRUE(popupChildInA);

        LOG_OUTPUT(L"The rejected requests left the flyout usable in its own island.");
        RunOnUIThread([&]() { flyout->ShowAt(buttonA); });
        VERIFY_IS_TRUE(openedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        bool flyoutInA = false, textInA = false;
        RunOnUIThread([&]()
        {
            flyoutInA = SameObject(flyout->XamlRoot, buttonA->XamlRoot);
            textInA = SameObject(flyoutText->XamlRoot, buttonA->XamlRoot);
            flyout->Hide();
        });
        VERIFY_IS_TRUE(closedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)));
        VERIFY_ARE_EQUAL(1, *opening);
        VERIFY_ARE_EQUAL(1, openedEvent->TimesFired());
        VERIFY_IS_TRUE(flyoutInA);
        VERIFY_IS_TRUE(textInA);
    }

    void XamlIslandRootHostingIntegrationTests::ClosedFlyoutOpensInSecondWindowAndBackInFirst()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto flyout = CreateFlyout();
        auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Show the closed flyout in window B.");
        VerifyOpensInWindowOf(windows.buttonB, flyout, windows.buttonA);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Show it in window A again.");
        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
        FlyoutHelper::HideFlyout(flyout);
    }

    void XamlIslandRootHostingIntegrationTests::FlyoutOpensInSecondWindowRightAfterHide()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto flyout = CreateFlyout();
        auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);

        Event closedEvent;
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);
        closedRegistration.Attach(flyout, [&]() { closedEvent.Set(); });

        LOG_OUTPUT(L"Show the flyout in window B while it still closes in window A.");
        ShowFlyout(flyout, [&]()
        {
            flyout->Hide();
            flyout->ShowAt(windows.buttonB);
        });
        closedEvent.WaitForDefault();
        VerifyIsOpenOnlyInWindowOf(windows.buttonB, flyout, windows.buttonA);
        FlyoutHelper::HideFlyout(flyout);
    }

    void XamlIslandRootHostingIntegrationTests::NestedFlyoutReopensTopLevelInSameAndSecondWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        xaml_controls::Flyout^ parent = nullptr;
        xaml_controls::Button^ insideParent = nullptr;
        auto child = CreateFlyout();
        auto releaseObjects = ReleaseOnUIThreadNoThrow([&]() { insideParent = nullptr; parent = nullptr; child = nullptr; });

        RunOnUIThread([&]()
        {
            insideParent = ref new xaml_controls::Button();
            insideParent->Content = L"Inside";
            parent = ref new xaml_controls::Flyout();
            parent->Content = insideParent;
        });

        LOG_OUTPUT(L"Reopen an open child flyout at a top-level target in the same window.");
        ShowFlyout(parent, [&]() { parent->ShowAt(windows.buttonA); });
        ShowFlyout(child, [&]() { child->ShowAt(insideParent); });
        ShowFlyout(child, [&]() { child->ShowAt(windows.buttonA); });
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(parent->IsOpen, L"Reopening a child flyout in the same window should keep its parent open.");
            VERIFY_IS_TRUE(child->IsOpen, L"The child flyout should reopen at the new same-window target.");
            VERIFY_IS_TRUE(SameObject(child->Target, windows.buttonA));
        });
        FlyoutHelper::HideFlyout(child);
        FlyoutHelper::HideFlyout(parent);

        LOG_OUTPUT(L"Hide a child flyout in window A and immediately reopen it top-level in window B.");
        ShowFlyout(parent, [&]() { parent->ShowAt(windows.buttonA); });
        ShowFlyout(child, [&]() { child->ShowAt(insideParent); });

        Event closedEvent;
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);
        closedRegistration.Attach(child, [&]() { closedEvent.Set(); });

        ShowFlyout(child, [&]()
        {
            child->Hide();
            child->ShowAt(windows.buttonB);
        });
        closedEvent.WaitForDefault();
        VerifyIsOpenOnlyInWindowOf(windows.buttonB, child, windows.buttonA);
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(parent->IsOpen, L"Opening the moved flyout top-level in window B should close the previous top-level parent.");
            VERIFY_IS_TRUE(SameObject(child->Target, windows.buttonB));
        });
        FlyoutHelper::HideFlyout(child);
    }

    void XamlIslandRootHostingIntegrationTests::SharedFlyoutsOpenInBothWindows()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto buttonFlyout = CreateFlyout();
        auto contextFlyout = CreateFlyout();
        auto releaseFlyouts = ReleaseOnUIThreadNoThrow([&]() { buttonFlyout = nullptr; contextFlyout = nullptr; });

        RunOnUIThread([&]()
        {
            windows.buttonA->Flyout = buttonFlyout;
            windows.buttonB->Flyout = buttonFlyout;
            windows.panelA->ContextFlyout = contextFlyout;
            windows.panelB->ContextFlyout = contextFlyout;
        });

        for (auto flyout : { buttonFlyout, contextFlyout })
        {
            LOG_OUTPUT(L"The flyout was set in window B last, and is shown in window A first.");
            VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
            FlyoutHelper::HideFlyout(flyout);

            VerifyOpensInWindowOf(windows.buttonB, flyout, windows.buttonA);
            FlyoutHelper::HideFlyout(flyout);
        }
    }

    void XamlIslandRootHostingIntegrationTests::ContextFlyoutOpensInWindowThatItsElementMovedTo()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto flyout = CreateFlyout();
        auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

        RunOnUIThread([&]() { windows.buttonA->ContextFlyout = flyout; });
        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Move the button of window A to window B.");
        RunOnUIThread([&]() { windows.panelA->Children->Clear(); });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { windows.panelB->Children->Append(windows.buttonA); });
        TestServices::WindowHelper->WaitForIdle();

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.panelA);
        FlyoutHelper::HideFlyout(flyout);
    }

    void XamlIslandRootHostingIntegrationTests::SubMenuOpensInWindowOfItsMenu()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subItem = nullptr;
        auto releaseMenu = ReleaseOnUIThreadNoThrow([&]() { subItem = nullptr; menu = nullptr; });

        RunOnUIThread([&]()
        {
            auto item = ref new xaml_controls::MenuFlyoutItem();
            item->Text = "item";
            subItem = ref new xaml_controls::MenuFlyoutSubItem();
            subItem->Text = "sub menu";
            subItem->Items->Append(item);
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(subItem);
        });

        auto openSubMenu = [&]()
        {
            RunOnUIThread([&]()
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(subItem);
                safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse))->Expand();
            });
            TestServices::WindowHelper->WaitForIdle();
        };

        VerifyOpensInWindowOf(windows.buttonA, menu, windows.buttonB);
        openSubMenu();
        VerifyIsOpenOnlyInWindowOf(windows.buttonA, menu, windows.buttonB, 2);
        FlyoutHelper::HideFlyout(menu);

        VerifyOpensInWindowOf(windows.buttonB, menu, windows.buttonA);
        openSubMenu();
        VerifyIsOpenOnlyInWindowOf(windows.buttonB, menu, windows.buttonA, 2);
        FlyoutHelper::HideFlyout(menu);
    }

    void XamlIslandRootHostingIntegrationTests::MenuOpensAtRequestedPointOfSecondWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        xaml_controls::MenuFlyout^ usedMenu = nullptr;
        xaml_controls::MenuFlyout^ newMenu = nullptr;
        auto releaseMenus = ReleaseOnUIThreadNoThrow([&]() { usedMenu = nullptr; newMenu = nullptr; });

        wf::Rect screenFromA = {};
        wf::Rect screenFromB = {};
        RunOnUIThread([&]()
        {
            usedMenu = ref new xaml_controls::MenuFlyout();
            usedMenu->Items->Append(ref new xaml_controls::MenuFlyoutItem());
            newMenu = ref new xaml_controls::MenuFlyout();
            newMenu->Items->Append(ref new xaml_controls::MenuFlyoutItem());

            wf::Point offset = {};
            wf::Point target = {};
            wf::Rect inputPane = {};
            TestServices::WindowHelper->GetAvailableMonitorBounds(windows.panelA, wf::Point(0, 0), &screenFromA, &offset, &target, &inputPane);
            TestServices::WindowHelper->GetAvailableMonitorBounds(windows.panelB, wf::Point(0, 0), &screenFromB, &offset, &target, &inputPane);
        });

        VerifyOpensInWindowOf(windows.buttonA, usedMenu, windows.buttonB);
        FlyoutHelper::HideFlyout(usedMenu);

        // Window A is closer to the left edge of the screen. As a point of window B this one is on the screen, and as a
        // point of window A it would be beyond the edge.
        const wf::Point point((screenFromA.X + screenFromB.X) / 2, 0);

        auto openAtPoint = [&](xaml_controls::MenuFlyout^ menu)
        {
            ShowFlyout(menu, [&]() { menu->ShowAt(windows.buttonB, point); });
            VerifyIsOpenOnlyInWindowOf(windows.buttonB, menu, windows.buttonA);
            xaml::FrameworkElement^ presenter = nullptr;
            RunOnUIThread([&]()
            {
                presenter = safe_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(windows.buttonB->XamlRoot)->GetAt(0)->Child);
            });
            const wf::Rect bounds = ControlHelper::GetBounds(presenter);
            FlyoutHelper::HideFlyout(menu);
            return bounds;
        };

        const wf::Rect expected = openAtPoint(newMenu);
        const wf::Rect actual = openAtPoint(usedMenu);
        LOG_OUTPUT(L"A new menu opens at (%.1f,%.1f), the one from window A at (%.1f,%.1f).", expected.X, expected.Y, actual.X, actual.Y);
        VERIFY_IS_LESS_THAN(expected.X, screenFromA.X);
        VERIFY_IS_TRUE(ControlHelper::AreClose(wf::Point(expected.X, expected.Y), wf::Point(actual.X, actual.Y), 0.5f));
    }

    void XamlIslandRootHostingIntegrationTests::OpenFlyoutStaysInItsWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto flyout = CreateFlyout();
        auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);

        auto closingRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closing);
        closingRegistration.Attach(
            flyout,
            ref new wf::TypedEventHandler<xaml_primitives::FlyoutBase^, xaml_primitives::FlyoutBaseClosingEventArgs^>(
                [](xaml_primitives::FlyoutBase^, xaml_primitives::FlyoutBaseClosingEventArgs^ args) { args->Cancel = true; }));

        HRESULT resultWhileOpen = S_OK;
        HRESULT resultAfterCanceledHide = S_OK;
        {
            DisableErrorReportingScopeGuard expectedErrors;
            RunOnUIThread([&]()
            {
                resultWhileOpen = CaptureHResult([&]() { flyout->ShowAt(windows.buttonB); });
                flyout->Hide();
                resultAfterCanceledHide = CaptureHResult([&]() { flyout->ShowAt(windows.buttonB); });
            });
        }
        VERIFY_ARE_EQUAL(E_INVALIDARG, resultWhileOpen);
        VERIFY_ARE_EQUAL(E_INVALIDARG, resultAfterCanceledHide);
        VerifyIsOpenOnlyInWindowOf(windows.buttonA, flyout, windows.buttonB);

        closingRegistration.Detach();
        FlyoutHelper::HideFlyout(flyout);
    }

    void XamlIslandRootHostingIntegrationTests::FlyoutStaysInWindowThatAppChose()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        for (const bool wasShown : { false, true })
        {
            LOG_OUTPUT(L"Set the XamlRoot %s the flyout was shown.", wasShown ? L"after" : L"before");
            auto flyout = CreateFlyout();
            auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });
            if (wasShown)
            {
                VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
                FlyoutHelper::HideFlyout(flyout);
            }

            HRESULT result = S_OK;
            {
                DisableErrorReportingScopeGuard expectedErrors;
                RunOnUIThread([&]()
                {
                    flyout->XamlRoot = windows.buttonA->XamlRoot;
                    result = CaptureHResult([&]() { flyout->ShowAt(windows.buttonB); });
                });
            }
            VERIFY_ARE_EQUAL(E_INVALIDARG, result);

            VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
            FlyoutHelper::HideFlyout(flyout);
        }
    }

    void XamlIslandRootHostingIntegrationTests::FlyoutOpensInOtherWindowsAfterWindowThatAppChoseCloses()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto flyout = CreateFlyout();
        xaml_controls::Button^ buttonC = nullptr;
        auto releaseObjects = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; buttonC = nullptr; });
        IslandHost hostC;
        auto closeHostC = wil::scope_exit([&]() { CloseIslandHostNoThrow(hostC); });

        RunOnUIThread([&]()
        {
            buttonC = ref new xaml_controls::Button();
            buttonC->Content = "window C";
            const auto originA = ReadIslandScreenPoint(windows.panelA, wf::Point(0, 0)).offset;
            OpenIslandHost(hostC, static_cast<int>(originA.X) + 100, static_cast<int>(originA.Y) + 200, 400, 300, buttonC);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(hostC.initialized);
        if (!hostC.initialized)
        {
            return;
        }

        RunOnUIThread([&]() { flyout->XamlRoot = buttonC->XamlRoot; });
        VerifyOpensInWindowOf(buttonC, flyout, windows.buttonA);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Close window C.");
        CloseIslandHostNoThrow(hostC);
        TestServices::WindowHelper->WaitForIdle();

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
        FlyoutHelper::HideFlyout(flyout);
        VerifyOpensInWindowOf(windows.buttonB, flyout, windows.buttonA);
        FlyoutHelper::HideFlyout(flyout);
    }

    void XamlIslandRootHostingIntegrationTests::SubMenuWithHideAnimationOpensInWindowOfItsMenu()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::MenuFlyoutSubItem^ subItem = nullptr;
        xaml_primitives::Popup^ subMenuPopup = nullptr;
        auto releaseMenu = ReleaseOnUIThreadNoThrow([&]()
        {
            if (subMenuPopup && subMenuPopup->Child)
            {
                xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(subMenuPopup->Child, nullptr);
            }
            subMenuPopup = nullptr;
            subItem = nullptr;
            menu = nullptr;
        });

        RunOnUIThread([&]()
        {
            auto item = ref new xaml_controls::MenuFlyoutItem();
            item->Text = "item";
            subItem = ref new xaml_controls::MenuFlyoutSubItem();
            subItem->Text = "sub menu";
            subItem->Items->Append(item);
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(subItem);
        });

        auto openMenuAndSubMenu = [&](xaml::FrameworkElement^ target, xaml::UIElement^ elementInOtherWindow)
        {
            VerifyOpensInWindowOf(target, menu, elementInOtherWindow);
            RunOnUIThread([&]()
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(subItem);
                safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse))->Expand();
            });
            TestServices::WindowHelper->WaitForIdle();
            VerifyIsOpenOnlyInWindowOf(target, menu, elementInOtherWindow, 2);
        };

        // The open popups are listed with the newest one first, so the sub menu comes before its menu.
        auto setHideAnimationOfSubMenu = [&](xaml::UIElement^ elementInWindow, long long duration)
        {
            RunOnUIThread([&]()
            {
                subMenuPopup = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(elementInWindow->XamlRoot)->GetAt(0);
                auto compositor = xaml_hosting::ElementCompositionPreview::GetElementVisual(subMenuPopup->Child)->Compositor;
                auto hide = compositor->CreateScalarKeyFrameAnimation();
                hide->InsertKeyFrame(1.0f, 0.0f);
                hide->Duration = wf::TimeSpan{ duration };
                hide->Target = L"Opacity";
                xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(subMenuPopup->Child, hide);
            });
            TestServices::WindowHelper->WaitForIdle();
        };

        openMenuAndSubMenu(windows.buttonA, windows.buttonB);
        setHideAnimationOfSubMenu(windows.buttonA, 1000000000LL); // 100 s, far longer than the test
        FlyoutHelper::HideFlyout(menu);
        VERIFY_IS_TRUE(TestServices::WindowHelper->IsKeepingVisible(subMenuPopup));

        LOG_OUTPUT(L"Open both in window B while the sub menu still hides in window A.");
        openMenuAndSubMenu(windows.buttonB, windows.buttonA);
        VERIFY_IS_FALSE(TestServices::WindowHelper->IsKeepingVisible(subMenuPopup));

        setHideAnimationOfSubMenu(windows.buttonB, 10000LL); // 1 ms
        FlyoutHelper::HideFlyout(menu);
        for (int i = 0; i < 100 && TestServices::WindowHelper->IsKeepingVisible(subMenuPopup); ++i)
        {
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
        }
        VERIFY_IS_FALSE(TestServices::WindowHelper->IsKeepingVisible(subMenuPopup));

        LOG_OUTPUT(L"Open both in window A after the sub menu was hidden in window B.");
        openMenuAndSubMenu(windows.buttonA, windows.buttonB);
        FlyoutHelper::HideFlyout(menu);
    }

    void XamlIslandRootHostingIntegrationTests::RemovedTargetLeavesFlyoutInItsWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto flyout = CreateFlyout();
        auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
        FlyoutHelper::HideFlyout(flyout);

        RunOnUIThread([&]() { windows.panelB->Children->Clear(); });
        TestServices::WindowHelper->WaitForIdle();

        HRESULT result = S_OK;
        bool isInWindowA = false;
        {
            DisableErrorReportingScopeGuard expectedErrors;
            RunOnUIThread([&]()
            {
                result = CaptureHResult([&]() { flyout->ShowAt(windows.buttonB); });
                isInWindowA = SameObject(flyout->XamlRoot, windows.buttonA->XamlRoot);
            });
        }
        VERIFY_ARE_EQUAL(E_INVALIDARG, result);
        VERIFY_IS_TRUE(isInWindowA);

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.panelB);
        FlyoutHelper::HideFlyout(flyout);
    }

    void XamlIslandRootHostingIntegrationTests::FlyoutWithInvalidPositionStaysInItsWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        auto flyout = CreateFlyout();
        auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

        VerifyOpensInWindowOf(windows.buttonA, flyout, windows.buttonB);
        FlyoutHelper::HideFlyout(flyout);

        HRESULT result = S_OK;
        bool isInWindowA = false;
        {
            DisableErrorReportingScopeGuard expectedErrors;
            RunOnUIThread([&]()
            {
                auto options = ref new xaml_primitives::FlyoutShowOptions();
                options->Position = wf::Point(std::numeric_limits<float>::quiet_NaN(), 0);
                result = CaptureHResult([&]() { flyout->ShowAt(windows.buttonB, options); });
                isInWindowA = SameObject(flyout->XamlRoot, windows.buttonA->XamlRoot);
            });
        }
        VERIFY_ARE_EQUAL(E_INVALIDARG, result);
        VERIFY_IS_TRUE(isInWindowA);

        VerifyOpensInWindowOf(windows.buttonB, flyout, windows.buttonA);
        FlyoutHelper::HideFlyout(flyout);
    }

    void XamlIslandRootHostingIntegrationTests::TransientFlyoutPassesInputToItsWindow()
    {
        TestCleanupWrapper cleanup;

        for (const auto showMode : { xaml_primitives::FlyoutShowMode::Transient, xaml_primitives::FlyoutShowMode::TransientWithDismissOnPointerMoveAway })
        {
            for (const bool lightDismiss : { false, true })
            {
                LOG_OUTPUT(L"Show mode %d, closed by %s.", static_cast<int>(showMode), lightDismiss ? L"light dismiss" : L"Hide()");
                TwoWindows windows;
                auto flyout = CreateFlyout();
                auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

                // Close to the flyout in window A, and not over window B.
                TestServices::InputHelper->MoveMouse(windows.buttonA);
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]() { flyout->ShowMode = showMode; });

                auto openAndClose = [&](xaml::FrameworkElement^ target, xaml::UIElement^ elementInOtherWindow)
                {
                    VerifyOpensInWindowOf(target, flyout, elementInOtherWindow);
                    VerifyPassesInputToWindowOf(target, flyout);
                    if (lightDismiss)
                    {
                        CloseByLightDismiss(flyout, target);
                    }
                    else
                    {
                        FlyoutHelper::HideFlyout(flyout);
                    }
                };
                openAndClose(windows.buttonA, windows.buttonB);
                openAndClose(windows.buttonB, windows.buttonA);
                openAndClose(windows.buttonA, windows.buttonB);

                LOG_OUTPUT(L"A standard flyout doesn't pass the input on.");
                RunOnUIThread([&]() { flyout->ShowMode = xaml_primitives::FlyoutShowMode::Standard; });
                VerifyOpensInWindowOf(windows.buttonB, flyout, windows.buttonA);
                RunOnUIThread([&]() { VERIFY_IS_TRUE(flyout->OverlayInputPassThroughElement == nullptr); });
                FlyoutHelper::HideFlyout(flyout);
            }
        }
    }

    void XamlIslandRootHostingIntegrationTests::PointerMoveAwayClosesFlyoutInItsNewWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        xaml_controls::Flyout^ flyout = nullptr;
        auto releaseFlyout = ReleaseOnUIThreadNoThrow([&]() { flyout = nullptr; });

        RunOnUIThread([&]()
        {
            windows.panelA->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Green);
            flyout = ref new xaml_controls::Flyout();
            flyout->Content = MakeBorder(100, 50);
            flyout->Placement = xaml_primitives::FlyoutPlacementMode::Bottom;
            flyout->ShowMode = xaml_primitives::FlyoutShowMode::TransientWithDismissOnPointerMoveAway;
        });

        for (const bool closeWindowB : { false, true })
        {
            TestServices::InputHelper->MoveMouse(windows.buttonA);
            TestServices::WindowHelper->WaitForIdle();

            VerifyOpensInWindowOf(windows.buttonB, flyout, windows.buttonA);
            CloseByLightDismiss(flyout, windows.buttonB);
            if (closeWindowB)
            {
                LOG_OUTPUT(L"Close window B.");
                CloseIslandHostNoThrow(windows.hostB);
                TestServices::WindowHelper->WaitForIdle();
            }

            ShowFlyout(flyout, [&]() { flyout->ShowAt(windows.buttonA); });
            VerifyPassesInputToWindowOf(windows.buttonA, flyout);

            Event closedEvent;
            auto closedRegistration = CreateSafeEventRegistration(xaml_controls::Flyout, Closed);
            closedRegistration.Attach(flyout, [&]() { closedEvent.Set(); });

            LOG_OUTPUT(L"Move the mouse further than 80 px below the flyout, to the left of window B.");
            TestServices::InputHelper->MoveMouse(wf::Point(50, 300));
            closedEvent.WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    void XamlIslandRootHostingIntegrationTests::CommandBarFlyoutBackdropFollowsItsWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        xaml_controls::CommandBarFlyout^ flyout = nullptr;
        xaml_primitives::CommandBarFlyoutCommandBar^ commandBar = nullptr;
        BackdropConnectionRecorder^ backdrop = nullptr;
        auto releaseObjects = ReleaseOnUIThreadNoThrow([&]() { backdrop = nullptr; commandBar = nullptr; flyout = nullptr; });

        RunOnUIThread([&]()
        {
            flyout = ref new xaml_controls::CommandBarFlyout();
            flyout->PrimaryCommands->Append(ref new xaml_controls::AppBarButton());
        });

        ShowFlyout(flyout, [&]() { flyout->ShowAt(windows.buttonA); });
        RunOnUIThread([&]()
        {
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(windows.buttonA->XamlRoot);
            for (unsigned int i = 0; i < popups->Size && !commandBar; ++i)
            {
                if (auto presenter = dynamic_cast<xaml_controls::FlyoutPresenter^>(popups->GetAt(i)->Child))
                {
                    commandBar = dynamic_cast<xaml_primitives::CommandBarFlyoutCommandBar^>(presenter->Content);
                }
            }
            if (commandBar)
            {
                backdrop = ref new BackdropConnectionRecorder();
                commandBar->SystemBackdrop = backdrop;
            }
        });
        VERIFY_IS_TRUE(commandBar != nullptr);
        if (!commandBar)
        {
            return;
        }

        // The command bar connects two targets: one for the primary commands and one for the overflow popup.
        auto verifyConnections = [&](xaml::UIElement^ element, size_t expectedConnected, size_t expectedDisconnected)
        {
            RunOnUIThread([&]()
            {
                const auto& roots = backdrop->m_connectedRoots;
                VERIFY_ARE_EQUAL(expectedConnected, roots.size());
                VERIFY_ARE_EQUAL(expectedDisconnected, backdrop->m_disconnectedCount);
                VERIFY_IS_TRUE(roots.size() >= 2
                    && SameObject(roots[roots.size() - 1], element->XamlRoot)
                    && SameObject(roots[roots.size() - 2], element->XamlRoot));
            });
        };
        verifyConnections(windows.buttonA, 2, 0);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Show the flyout in the same window again.");
        ShowFlyout(flyout, [&]() { flyout->ShowAt(windows.buttonA); });
        verifyConnections(windows.buttonA, 2, 0);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Show it in window B, and then in window A again.");
        ShowFlyout(flyout, [&]() { flyout->ShowAt(windows.buttonB); });
        verifyConnections(windows.buttonB, 4, 2);
        FlyoutHelper::HideFlyout(flyout);

        ShowFlyout(flyout, [&]() { flyout->ShowAt(windows.buttonA); });
        verifyConnections(windows.buttonA, 6, 4);
        FlyoutHelper::HideFlyout(flyout);

        RunOnUIThread([&]() { commandBar->SystemBackdrop = nullptr; });
        verifyConnections(windows.buttonA, 6, 6);
    }

    void XamlIslandRootHostingIntegrationTests::OverflowButtonMenuPassesInputToItsWindow()
    {
        TestCleanupWrapper cleanup;
        TwoWindows windows;
        xaml_controls::MenuFlyout^ menu = nullptr;
        xaml_controls::CommandBar^ barA = nullptr;
        xaml_controls::CommandBar^ barB = nullptr;
        xaml_controls::AppBarButton^ commandA = nullptr;
        xaml_controls::AppBarButton^ commandB = nullptr;
        auto releaseObjects = ReleaseOnUIThreadNoThrow([&]() { commandA = nullptr; commandB = nullptr; barA = nullptr; barB = nullptr; menu = nullptr; });

        RunOnUIThread([&]()
        {
            menu = ref new xaml_controls::MenuFlyout();
            menu->Items->Append(ref new xaml_controls::MenuFlyoutItem());

            commandA = ref new xaml_controls::AppBarButton();
            commandA->Flyout = menu;
            barA = ref new xaml_controls::CommandBar();
            barA->IsSticky = true;
            barA->SecondaryCommands->Append(commandA);
            windows.panelA->Children->Append(barA);

            commandB = ref new xaml_controls::AppBarButton();
            commandB->Flyout = menu;
            barB = ref new xaml_controls::CommandBar();
            barB->IsSticky = true;
            barB->SecondaryCommands->Append(commandB);
            windows.panelB->Children->Append(barB);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Both overflow menus stay open, so that only showing the menu moves it to the other window.
        RunOnUIThread([&]()
        {
            barA->IsOpen = true;
            barB->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto openAndClose = [&](xaml_controls::AppBarButton^ command)
        {
            ShowFlyout(menu, [&]()
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(command);
                safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse))->Expand();
            });
            RunOnUIThread([&]() { VERIFY_IS_TRUE(SameObject(menu->XamlRoot, command->XamlRoot)); });
            VerifyPassesInputToWindowOf(command, menu);
            FlyoutHelper::HideFlyout(menu);
        };
        openAndClose(commandA);
        openAndClose(commandB);
        openAndClose(commandA);

        // Open the shared menu on commandB and try expanding commandA + collapsing barA:
        // neither may mutate or hide B's open menu.
        ShowFlyout(menu, [&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(commandB);
            safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse))->Expand();
        });
        RunOnUIThread([&]()
        {
            auto peerA = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(commandA);
            auto expandCollapseA = safe_cast<xaml_automation::Provider::IExpandCollapseProvider^>(peerA->GetPattern(xaml_automation_peers::PatternInterface::ExpandCollapse));
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapseA->ExpandCollapseState,
                L"commandA should report Collapsed while the shared menu is open on commandB.");
            expandCollapseA->Expand();
            VERIFY_ARE_EQUAL(xaml_automation::ExpandCollapseState::Collapsed, expandCollapseA->ExpandCollapseState,
                L"Expanding commandA while the shared menu is open on commandB must be a no-op.");
            expandCollapseA->Collapse();
            VERIFY_IS_TRUE(menu->IsOpen, L"Collapsing commandA must not hide the shared menu while it is open on commandB.");
            barA->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(menu->IsOpen, L"Closing barA must not hide the shared menu while it is open on commandB.");
            VERIFY_IS_TRUE(SameObject(menu->XamlRoot, commandB->XamlRoot));
        });
        VerifyPassesInputToWindowOf(commandB, menu);
        FlyoutHelper::HideFlyout(menu);

        // Moving the shared menu from commandB's overflow to a regular transient target in window A
        // must update OverlayInputPassThroughElement to window A and detach stale ParentMenu from barB.
        ShowFlyout(menu, [&]()
        {
            auto options = ref new xaml_primitives::FlyoutShowOptions();
            options->ShowMode = xaml_primitives::FlyoutShowMode::Transient;
            menu->ShowAt(windows.buttonA, options);
        });
        VerifyPassesInputToWindowOf(windows.buttonA, menu);
        RunOnUIThread([&]()
        {
            auto item = safe_cast<xaml_controls::MenuFlyoutItem^>(menu->Items->GetAt(0));
            auto itemPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(item);
            safe_cast<xaml_automation::Provider::IInvokeProvider^>(itemPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke))->Invoke();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(menu->IsOpen, L"Invoking the item in window A should close window A's menu.");
            VERIFY_IS_TRUE(barB->IsOpen, L"Invoking the moved menu in window A must not close barB in window B.");
        });

        RunOnUIThread([&]()
        {
            barB->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void XamlIslandRootHostingIntegrationTests::WindowedPopupInAppBridgedXamlIslandGetsPopupSiteBridgeWindow()
    {
        TestCleanupWrapper cleanup;
        LoadMainWindowContent([]() { return ref new xaml_controls::Grid(); });

        struct AppIsland
        {
            HWND hwnd = nullptr;
            xaml::XamlIsland^ island;
            Microsoft::UI::Content::DesktopChildSiteBridge^ bridge;
            xaml_primitives::Popup^ popup;
        } app;
        // Close order: popup, island content, island, bridge, window (island members are never touched after Close).
        auto closeAll = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    try
                    {
                        if (app.popup) { app.popup->IsOpen = false; }
                        if (app.island) { app.island->Content = nullptr; delete app.island; }
                        if (app.bridge) { delete app.bridge; }
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Cleanup: closing the app island failed.");
                    }
                    app.popup = nullptr;
                    app.island = nullptr;
                    app.bridge = nullptr;
                    if (app.hwnd)
                    {
                        ::DestroyWindow(app.hwnd);
                        app.hwnd = nullptr;
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the app island failed.");
            }
        });

        HWND bridgeHwnd = nullptr;
        RunOnUIThread([&]()
        {
            app.hwnd = CreateHostWindow(60, 80, 400, 300);
            if (!app.hwnd)
            {
                return;
            }
            app.island = ref new xaml::XamlIsland();
            app.bridge = Microsoft::UI::Content::DesktopChildSiteBridge::CreateWithDispatcherQueue(app.island->ContentIsland->DispatcherQueue, WindowIdOf(app.hwnd));
            app.bridge->Connect(app.island->ContentIsland);
            app.bridge->MoveAndResize({ 0, 0, 400, 300 });
            app.bridge->Show();
            bridgeHwnd = HwndOf(app.bridge->WindowId);

            auto root = ref new xaml_controls::Grid();
            app.popup = ref new xaml_primitives::Popup();
            app.popup->ShouldConstrainToRootBounds = false;
            app.popup->HorizontalOffset = 50;
            app.popup->VerticalOffset = 40;
            app.popup->Child = MakeBorder(120, 80);
            root->Children->Append(app.popup);
            app.island->Content = root;
        });
        VERIFY_IS_NOT_NULL(app.popup);
        VERIFY_IS_NOT_NULL(bridgeHwnd);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]() { app.popup->IsOpen = true; });
        TestServices::WindowHelper->WaitForIdle();

        PopupWindowState opened;
        float scale = 0;
        RunOnUIThread([&]()
        {
            opened = ReadPopupWindow(app.popup);
            scale = static_cast<float>(app.popup->XamlRoot->RasterizationScale);
            app.popup->HorizontalOffset = 130;
            app.popup->VerticalOffset = 90;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_FALSE(opened.constrained);
        VERIFY_IS_NOT_NULL(opened.hwnd);
        VERIFY_IS_TRUE(opened.visible);
        VERIFY_IS_TRUE(opened.hwnd != app.hwnd && opened.hwnd != bridgeHwnd);
        VERIFY_IS_GREATER_THAN(scale, 0.0f);

        PopupWindowState moved;
        RunOnUIThread([&]()
        {
            moved = ReadPopupWindow(app.popup);
            app.popup->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        // Popup offsets move the popup window by the same amount (in physical pixels); its size stays.
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs((moved.rect.left - opened.rect.left) - 80.0f * scale), 1.0f);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs((moved.rect.top - opened.rect.top) - 50.0f * scale), 1.0f);
        VERIFY_ARE_EQUAL(opened.rect.right - opened.rect.left, moved.rect.right - moved.rect.left);
        VERIFY_ARE_EQUAL(opened.rect.bottom - opened.rect.top, moved.rect.bottom - moved.rect.top);

        bool visibleAfterClose = true;
        RunOnUIThread([&]()
        {
            visibleAfterClose = !!::IsWindowVisible(opened.hwnd);
            // Reopen after the app moved its host window: the popup is placed relative to the island's new origin.
            ::SetWindowPos(app.hwnd, nullptr, 60 + 70, 80 + 30, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            app.popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(visibleAfterClose);

        PopupWindowState reopened;
        RunOnUIThread([&]()
        {
            reopened = ReadPopupWindow(app.popup);
            app.popup->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(reopened.visible);
        VERIFY_ARE_EQUAL(moved.rect.left + 70, reopened.rect.left);
        VERIFY_ARE_EQUAL(moved.rect.top + 30, reopened.rect.top);
    }

    void XamlIslandRootHostingIntegrationTests::InjectedBackPressDismissesRegisteredLightDismissPopup()
    {
        TestCleanupWrapper cleanup;

        // Islands hosts never register XAML's back-button listeners (that integration is UWP-only), so the test registers
        // the light-dismiss Popup with the back-button integration itself, as the product does in UWP.
        using RegisterFn = HRESULT(STDAPICALLTYPE*)(ABI::Microsoft::Internal::FrameworkUdk::IBackButtonPressedListener*);
        HMODULE udk = ::GetModuleHandleW(L"Microsoft.Internal.FrameworkUdk.dll");
        VERIFY_IS_NOT_NULL(udk);
        const auto registerListener = reinterpret_cast<RegisterFn>(::GetProcAddress(udk, "BackButtonIntegration_RegisterListener"));
        const auto unregisterListener = reinterpret_cast<RegisterFn>(::GetProcAddress(udk, "BackButtonIntegration_UnregisterListener"));
        VERIFY_IS_NOT_NULL(registerListener);
        VERIFY_IS_NOT_NULL(unregisterListener);

        xaml_primitives::Popup^ popup = nullptr;
        Microsoft::WRL::ComPtr<ABI::Microsoft::Internal::FrameworkUdk::IBackButtonPressedListener> listener;
        auto closedCount = std::make_shared<int>(0);
        auto closed = std::make_shared<Event>();
        auto release = ReleaseOnUIThreadNoThrow([&]()
        {
            if (listener)
            {
                unregisterListener(listener.Get());
                listener.Reset();
            }
            if (popup)
            {
                popup->IsOpen = false;
            }
            popup = nullptr;
        });
        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            popup = ref new xaml_primitives::Popup();
            popup->IsLightDismissEnabled = true;
            popup->Child = MakeBorder(60, 40);
            root->Children->Append(popup);
            popup->Closed += ref new wf::EventHandler<Platform::Object^>([closedCount, closed](Platform::Object^, Platform::Object^)
            {
                ++*closedCount;
                closed->Set();
            });
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        HRESULT queryListener = E_FAIL;
        HRESULT registered = E_FAIL;
        RunOnUIThread([&]()
        {
            popup->IsOpen = true;
            queryListener = reinterpret_cast<IInspectable*>(popup)->QueryInterface(IID_PPV_ARGS(&listener));
            if (SUCCEEDED(queryListener))
            {
                registered = registerListener(listener.Get());
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        LOG_OUTPUT(L"Popup back-button listener QI 0x%08X, register 0x%08X", static_cast<unsigned int>(queryListener), static_cast<unsigned int>(registered));
        VERIFY_SUCCEEDED(queryListener);
        VERIFY_SUCCEEDED(registered);

        bool handled = false;
        TestServices::Utilities->InjectBackButtonPress(&handled);
        VERIFY_IS_TRUE(closed->WaitForNoThrow(std::chrono::milliseconds(10000)), L"The back press closed the light-dismiss popup.");
        TestServices::WindowHelper->WaitForIdle();
        bool openAfterFirst = true;
        RunOnUIThread([&]() { openAfterFirst = popup->IsOpen; });
        VERIFY_IS_TRUE(handled, L"The open light-dismiss popup handles the back press.");
        VERIFY_IS_FALSE(openAfterFirst);

        // The closed popup no longer consumes back presses.
        bool handledAgain = true;
        TestServices::Utilities->InjectBackButtonPress(&handledAgain);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(handledAgain, L"A closed popup does not handle the back press.");
        VERIFY_ARE_EQUAL(1, *closedCount);
    }

} } } } } }
