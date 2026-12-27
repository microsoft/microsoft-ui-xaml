// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "WindowedPopupCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <AutomationClient\AutomationClientManager.h>
#include <UIAutomationHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Popup {

    namespace
    {
        // Non-square window; scale 1 so window rects in physical pixels equal DIPs.
        const float c_windowWidth = 600.0f;
        const float c_windowHeight = 400.0f;

        // Medium drop-shadow insets that every windowed popup window includes (CThemeShadow::GetInsetsForWindowedPopup).
        const LONG c_shadowLeft = 10;
        const LONG c_shadowTop = 2;
        const LONG c_shadowWidth = 10 + 10;
        const LONG c_shadowHeight = 2 + 18;

        const wchar_t c_lightDismissPopupName[] = L"Light-dismiss popup";
        const wchar_t c_topPopupName[] = L"Unloading popup";
        const wchar_t c_olderLightDismissPopupName[] = L"Older light-dismiss popup";
        const wchar_t c_newerLightDismissPopupName[] = L"Newer light-dismiss popup";

        xaml_controls::Border^ CreateBorder(double width, double height, ::Windows::UI::Color color)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            border->Background = ref new xaml_media::SolidColorBrush(color);
            return border;
        }

        xaml_controls::Canvas^ LoadCanvasRoot()
        {
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(c_windowWidth, c_windowHeight), 1.0f);
            xaml_controls::Canvas^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::Canvas();
                root->Width = c_windowWidth;
                root->Height = c_windowHeight;
                root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return root;
        }

        void ClosePopupsNoThrow(std::vector<xaml_primitives::Popup^> popups)
        {
            try
            {
                RunOnUIThread([&]()
                {
                    for (auto popup : popups)
                    {
                        if (popup)
                        {
                            popup->IsOpen = false;
                        }
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the popups failed.");
            }
        }

        bool IsInOpenPopups(xaml_primitives::Popup^ popup, xaml::XamlRoot^ xamlRoot)
        {
            for (auto open : xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(xamlRoot))
            {
                if (ControlHelper::AreSameObject(open, popup))
                {
                    return true;
                }
            }
            return false;
        }

        struct LightDismissFlowsTo
        {
            bool found = false;
            int length = -1;
            std::wstring firstName;
        };

        // Locates the popup root's "Light Dismiss" element through the UIA client and reads the elements it flows to.
        LightDismissFlowsTo GetLightDismissFlowsTo()
        {
            LightDismissFlowsTo result;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                Automation::AutomationClient::UIAElementInfo info{};
                info.m_AutomationID = L"Light Dismiss";
                auto manager = Automation::AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoId(info);
                wrl::ComPtr<IUIAutomationElement> element;
                manager->GetCurrentUIAutomationElement(&element);
                if (!element)
                {
                    return;
                }
                result.found = true;
                wrl::ComPtr<IUIAutomationElementArray> flowsTo;
                if (FAILED(element->get_CurrentFlowsTo(&flowsTo)) || !flowsTo || FAILED(flowsTo->get_Length(&result.length)) || result.length < 1)
                {
                    return;
                }
                wrl::ComPtr<IUIAutomationElement> first;
                BSTR name = nullptr;
                if (SUCCEEDED(flowsTo->GetElement(0, &first)) && SUCCEEDED(first->get_CurrentName(&name)) && name)
                {
                    result.firstName = name;
                    SysFreeString(name);
                }
            });
            LOG_OUTPUT(L"  FlowsTo: %d element(s), first \"%s\"", result.length, result.firstName.c_str());
            return result;
        }

        struct PopupWindowState
        {
            UINT64 hwnd = 0;
            RECT rect{};
            LONG originX = 0;
            LONG originY = 0;
        };

        // The popup's own positioning window (0 when the popup is not windowed), its screen rect and the screen position
        // of the island origin.
        PopupWindowState GetPopupWindowState(xaml_primitives::Popup^ popup)
        {
            PopupWindowState state;
            RunOnUIThread([&]()
            {
                state.hwnd = TestServices::WindowHelper->Popup_GetWindow(popup);
                ::GetWindowRect(reinterpret_cast<HWND>(state.hwnd), &state.rect);
                const wf::Point origin = TestServices::WindowHelper->ConvertToPhysicalDisplayLocation(wf::Point(0, 0));
                state.originX = static_cast<LONG>(std::lround(origin.X));
                state.originY = static_cast<LONG>(std::lround(origin.Y));
            });
            LOG_OUTPUT(L"  window 0x%llx rect (%ld, %ld, %ld, %ld), island origin (%ld, %ld)", state.hwnd,
                state.rect.left, state.rect.top, state.rect.right, state.rect.bottom, state.originX, state.originY);
            return state;
        }

        // left/top are relative to the island origin.
        void VerifyPopupWindowRect(const PopupWindowState& state, LONG left, LONG top, LONG width, LONG height)
        {
            VERIFY_ARE_EQUAL(state.originX + left, state.rect.left);
            VERIFY_ARE_EQUAL(state.originY + top, state.rect.top);
            VERIFY_ARE_EQUAL(width, state.rect.right - state.rect.left);
            VERIFY_ARE_EQUAL(height, state.rect.bottom - state.rect.top);
        }

        struct DebugVisualState
        {
            int count = 0;
            ::Windows::UI::Color color{};
            wfn::float2 size{};
            wfn::float3 offset{};
            float rootX = 0;
            float rootY = 0;
        };

        // Finds the solid-color sprite visuals directly under the windowed popup's island root visual.
        DebugVisualState GetWindowedPopupDebugVisual(xaml_primitives::Popup^ popup)
        {
            DebugVisualState state;
            auto visuals = ref new Platform::Collections::Vector<Platform::Object^>();
            TestServices::WindowHelper->GetElementRenderedVisuals(popup, visuals);
            RunOnUIThread([&]()
            {
                auto islandRoot = visuals->Size == 1 ? dynamic_cast<WUComp::ContainerVisual^>(visuals->GetAt(0)) : nullptr;
                if (!islandRoot)
                {
                    return;
                }
                state.rootX = islandRoot->TransformMatrix.m41;
                state.rootY = islandRoot->TransformMatrix.m42;
                for (auto visual : islandRoot->Children)
                {
                    auto sprite = dynamic_cast<WUComp::SpriteVisual^>(visual);
                    auto brush = sprite ? dynamic_cast<WUComp::CompositionColorBrush^>(sprite->Brush) : nullptr;
                    if (brush)
                    {
                        ++state.count;
                        state.color = brush->Color;
                        state.size = sprite->Size;
                        state.offset = sprite->Offset;
                    }
                }
            });
            LOG_OUTPUT(L"  debug visuals %d: color #%02x%02x%02x%02x size (%f, %f) offset (%f, %f) root translation (%f, %f)", state.count,
                state.color.A, state.color.R, state.color.G, state.color.B, state.size.x, state.size.y, state.offset.x, state.offset.y, state.rootX, state.rootY);
            return state;
        }

        struct HitResult
        {
            unsigned int count = 0;
            bool hasContent = false;
            bool hasBorder = false;
            bool hasRoot = false;
        };

        HitResult HitTestScopedTo(wf::Point point, xaml::UIElement^ scope, xaml::UIElement^ content, xaml::UIElement^ border, xaml::UIElement^ root)
        {
            HitResult result;
            RunOnUIThread([&]()
            {
                for (auto element : xaml_media::VisualTreeHelper::FindElementsInHostCoordinates(point, scope))
                {
                    ++result.count;
                    result.hasContent |= ControlHelper::AreSameObject(element, content);
                    result.hasBorder |= ControlHelper::AreSameObject(element, border);
                    result.hasRoot |= ControlHelper::AreSameObject(element, root);
                }
            });
            LOG_OUTPUT(L"  hit (%f, %f): %u element(s), content %d border %d root %d", point.X, point.Y, result.count,
                result.hasContent, result.hasBorder, result.hasRoot);
            return result;
        }
    }

    bool WindowedPopupCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool WindowedPopupCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool WindowedPopupCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void WindowedPopupCoverageIntegrationTests::VerifyRotatedWindowedPopupFallsBackToRootBounds()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadCanvasRoot();
        xaml_controls::Canvas^ host = nullptr;
        xaml_primitives::Popup^ popup = nullptr;
        xaml_primitives::Popup^ reference = nullptr;
        xaml_controls::Border^ child = nullptr;
        auto closeOnExit = wil::scope_exit([&popup]() { ClosePopupsNoThrow({ popup }); });

        RunOnUIThread([&]()
        {
            host = ref new xaml_controls::Canvas();
            host->Width = 300;
            host->Height = 200;
            xaml_controls::Canvas::SetLeft(host, 30);
            xaml_controls::Canvas::SetTop(host, 20);

            popup = ref new xaml_primitives::Popup();
            popup->ShouldConstrainToRootBounds = false;
            popup->HorizontalOffset = 40;
            popup->VerticalOffset = 70;
            child = CreateBorder(120, 50, mu::Colors::Red);
            popup->Child = child;
            host->Children->Append(popup);
            root->Children->Append(host);

            // Never opened, so it reports what any popup that is not windowed reports (no window of its own).
            reference = ref new xaml_primitives::Popup();
            reference->XamlRoot = root->XamlRoot;
        });
        TestServices::WindowHelper->WaitForIdle();

        const UINT64 mainWindow = GetPopupWindowState(reference).hwnd;

        // Opens the popup, reads its window and whether the child is laid out in an open popup, and closes it again.
        auto openReadClose = [&](PopupWindowState* state, bool* childShown)
        {
            RunOnUIThread([&]() { popup->IsOpen = true; });
            TestServices::WindowHelper->WaitForIdle();
            *state = GetPopupWindowState(popup);
            RunOnUIThread([&]()
            {
                *childShown = popup->IsOpen && IsInOpenPopups(popup, root->XamlRoot) && child->ActualWidth == 120 && child->ActualHeight == 50;
                popup->IsOpen = false;
            });
            TestServices::WindowHelper->WaitForIdle();
        };

        PopupWindowState state;
        bool childShown = false;

        LOG_OUTPUT(L"Translation only: the popup is windowed; its window is the child bounds plus the shadow insets.");
        openReadClose(&state, &childShown);
        VERIFY_IS_TRUE(childShown);
        VERIFY_ARE_NOT_EQUAL(mainWindow, state.hwnd);
        VerifyPopupWindowRect(state, 30 + 40 - c_shadowLeft, 20 + 70 - c_shadowTop, 120 + c_shadowWidth, 50 + c_shadowHeight);

        LOG_OUTPUT(L"A rotated child makes the popup render inside the main window.");
        RunOnUIThread([&]()
        {
            auto rotation = ref new xaml_media::RotateTransform();
            rotation->Angle = 30;
            child->RenderTransform = rotation;
        });
        openReadClose(&state, &childShown);
        VERIFY_IS_TRUE(childShown);
        VERIFY_ARE_EQUAL(mainWindow, state.hwnd);

        LOG_OUTPUT(L"A rotated ancestor does the same.");
        RunOnUIThread([&]()
        {
            child->RenderTransform = nullptr;
            auto rotation = ref new xaml_media::RotateTransform();
            rotation->Angle = 15;
            host->RenderTransform = rotation;
        });
        openReadClose(&state, &childShown);
        VERIFY_IS_TRUE(childShown);
        VERIFY_ARE_EQUAL(mainWindow, state.hwnd);

        LOG_OUTPUT(L"An ancestor scale is allowed: the popup is windowed again and its window covers the scaled child.");
        RunOnUIThread([&]()
        {
            auto scale = ref new xaml_media::ScaleTransform();
            scale->ScaleX = 2;
            scale->ScaleY = 3;
            host->RenderTransform = scale;
        });
        openReadClose(&state, &childShown);
        VERIFY_IS_TRUE(childShown);
        VERIFY_ARE_NOT_EQUAL(mainWindow, state.hwnd);
        VerifyPopupWindowRect(state, 30 + 2 * 40 - c_shadowLeft, 20 + 3 * 70 - c_shadowTop, 2 * 120 + c_shadowWidth, 3 * 50 + c_shadowHeight);
    }

    void WindowedPopupCoverageIntegrationTests::VerifyActualBoundsModeSizesWindowAndDebugVisualFromChildActualSize()
    {
        TestCleanupWrapper cleanup;

        // Both features are read when the popup window is sized and when its visual tree is built, so turn them on
        // before the first open.
        RuntimeEnabledFeatureOverride actualBoundsMode(RuntimeFeatureBehavior::RuntimeEnabledFeature::WindowedPopupActualBoundsMode, true);
        RuntimeEnabledFeatureOverride debugVisual(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableWindowedPopupDebugVisual, true);

        auto root = LoadCanvasRoot();
        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::Border^ child = nullptr;
        auto closeOnExit = wil::scope_exit([&popup]() { ClosePopupsNoThrow({ popup }); });

        RunOnUIThread([&]()
        {
            popup = ref new xaml_primitives::Popup();
            popup->ShouldConstrainToRootBounds = false;
            popup->HorizontalOffset = 40;
            popup->VerticalOffset = 70;
            xaml_controls::Canvas::SetLeft(popup, 30);
            xaml_controls::Canvas::SetTop(popup, 20);
            child = CreateBorder(120, 50, mu::Colors::Red);
            child->Margin = { 15, 5, 0, 0 };
            popup->Child = child;
            root->Children->Append(popup);
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The window starts at the popup position plus its offsets and has the child's actual size; the margin is excluded.");
        auto state = GetPopupWindowState(popup);
        VerifyPopupWindowRect(state, 30 + 40 - c_shadowLeft, 20 + 70 - c_shadowTop, 120 + c_shadowWidth, 50 + c_shadowHeight);

        LOG_OUTPUT(L"The island root holds one translucent green debug visual, 1000 px larger than the popup bounds on every side.");
        auto debug = GetWindowedPopupDebugVisual(popup);
        VERIFY_ARE_EQUAL(1, debug.count);
        VERIFY_ARE_EQUAL(0x88, debug.color.A);
        VERIFY_ARE_EQUAL(0x00, debug.color.R);
        VERIFY_ARE_EQUAL(0xFF, debug.color.G);
        VERIFY_ARE_EQUAL(0x00, debug.color.B);
        VERIFY_ARE_EQUAL(120.0f + 2000.0f, debug.size.x);
        VERIFY_ARE_EQUAL(50.0f + 2000.0f, debug.size.y);
        // Popup.cpp (CPopup::PositionAndSizeWindowForWindowedPopup): the island root translates by minus the child's position
        // (Canvas position + offset + child margin) plus the shadow inset, and the debug visual's offset is that negated, 1000 px out.
        VERIFY_ARE_EQUAL(static_cast<float>(c_shadowLeft - (30 + 40 + 15)), debug.rootX);
        VERIFY_ARE_EQUAL(static_cast<float>(c_shadowTop - (20 + 70 + 5)), debug.rootY);
        VERIFY_ARE_EQUAL(static_cast<float>((30 + 40 + 15) - c_shadowLeft) - 1000.0f, debug.offset.x);
        VERIFY_ARE_EQUAL(static_cast<float>((20 + 70 + 5) - c_shadowTop) - 1000.0f, debug.offset.y);

        LOG_OUTPUT(L"Moving the popup moves only the window's left edge, and the debug visual's offset moves with the popup bounds.");
        const auto debugBeforeMove = debug;
        RunOnUIThread([&]() { popup->HorizontalOffset = 140; });
        TestServices::WindowHelper->WaitForIdle();
        state = GetPopupWindowState(popup);
        VerifyPopupWindowRect(state, 30 + 140 - c_shadowLeft, 20 + 70 - c_shadowTop, 120 + c_shadowWidth, 50 + c_shadowHeight);
        debug = GetWindowedPopupDebugVisual(popup);
        VERIFY_ARE_EQUAL(1, debug.count);
        VERIFY_ARE_EQUAL(120.0f + 2000.0f, debug.size.x);
        VERIFY_ARE_EQUAL(50.0f + 2000.0f, debug.size.y);
        // The offset is re-derived from the new popup bounds: +100 horizontally, unchanged vertically (a stale offset gives 0).
        VERIFY_ARE_EQUAL(debugBeforeMove.offset.x + 100.0f, debug.offset.x);
        VERIFY_ARE_EQUAL(debugBeforeMove.offset.y, debug.offset.y);
        VERIFY_ARE_EQUAL(static_cast<float>(c_shadowLeft - (30 + 140 + 15)), debug.rootX);
        VERIFY_ARE_EQUAL(static_cast<float>(c_shadowTop - (20 + 70 + 5)), debug.rootY);

        LOG_OUTPUT(L"Widening the child widens the window and the debug visual; the heights and the debug visual's offset stay.");
        RunOnUIThread([&]() { child->Width = 200; });
        TestServices::WindowHelper->WaitForIdle();
        state = GetPopupWindowState(popup);
        VerifyPopupWindowRect(state, 30 + 140 - c_shadowLeft, 20 + 70 - c_shadowTop, 200 + c_shadowWidth, 50 + c_shadowHeight);
        debug = GetWindowedPopupDebugVisual(popup);
        VERIFY_ARE_EQUAL(1, debug.count);
        VERIFY_ARE_EQUAL(200.0f + 2000.0f, debug.size.x);
        VERIFY_ARE_EQUAL(50.0f + 2000.0f, debug.size.y);
        VERIFY_ARE_EQUAL(static_cast<float>((30 + 140 + 15) - c_shadowLeft) - 1000.0f, debug.offset.x);
        VERIFY_ARE_EQUAL(static_cast<float>((20 + 70 + 5) - c_shadowTop) - 1000.0f, debug.offset.y);
    }

    void WindowedPopupCoverageIntegrationTests::VerifyPopupChildOwnershipAndDeferredOpenInIslands()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ panel = nullptr;
        xaml_primitives::Popup^ parsedPopup = nullptr;
        xaml_controls::Button^ parsedButton = nullptr;
        xaml_primitives::Popup^ ownerPopup = nullptr;
        xaml_controls::Button^ ownedButton = nullptr;
        xaml_controls::Button^ panelButton = nullptr;
        xaml_primitives::Popup^ depthPopup = nullptr;
        xaml_controls::Border^ depthChild = nullptr;
        auto closeOnExit = wil::scope_exit([&]() { ClosePopupsNoThrow({ parsedPopup, ownerPopup, depthPopup }); });

        // Without a live island a parsed popup falls back to the dummy main popup root, so show content first.
        xaml_controls::Grid^ liveGrid = nullptr;
        RunOnUIThread([&]()
        {
            liveGrid = ref new xaml_controls::Grid();
            TestServices::WindowHelper->WindowContent = liveGrid;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool loaded = false;
        bool openWhileParsed = false;
        bool listedWhileParsed = true;
        RunOnUIThread([&]()
        {
            try
            {
                // parsedPopup gets IsOpen after its Child while parsing, before it has a popup root.
                panel = dynamic_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Button x:Name='panelButton'/>"
                    L"  <Popup x:Name='parsedPopup'>"
                    L"    <Popup.Child><Button x:Name='parsedButton'/></Popup.Child>"
                    L"    <Popup.IsOpen>True</Popup.IsOpen>"
                    L"  </Popup>"
                    L"  <Popup x:Name='ownerPopup'><Button x:Name='ownedButton'/></Popup>"
                    L"</StackPanel>"));
                loaded = panel != nullptr;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"XamlReader.Load failed with 0x%08x", e->HResult);
            }
            if (!loaded)
            {
                return;
            }
            parsedPopup = dynamic_cast<xaml_primitives::Popup^>(panel->FindName(L"parsedPopup"));
            parsedButton = dynamic_cast<xaml_controls::Button^>(panel->FindName(L"parsedButton"));
            ownerPopup = dynamic_cast<xaml_primitives::Popup^>(panel->FindName(L"ownerPopup"));
            ownedButton = dynamic_cast<xaml_controls::Button^>(panel->FindName(L"ownedButton"));
            panelButton = dynamic_cast<xaml_controls::Button^>(panel->FindName(L"panelButton"));
            openWhileParsed = parsedPopup && parsedPopup->IsOpen;
            // Popup.cpp (CPopup::SetValue): IsOpen set while parsing without a popup root only marks the open as pending.
            listedWhileParsed = parsedPopup && IsInOpenPopups(parsedPopup, liveGrid->XamlRoot);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(loaded);
        VERIFY_IS_TRUE(parsedPopup && parsedButton && ownerPopup && ownedButton && panelButton);
        if (!loaded || !parsedPopup || !parsedButton || !ownerPopup || !ownedButton || !panelButton)
        {
            return;
        }
        LOG_OUTPUT(L"Parsing keeps IsOpen but does not open the popup before the panel is live.");
        VERIFY_IS_TRUE(openWhileParsed);
        VERIFY_IS_FALSE(listedWhileParsed);

        RunOnUIThread([&]() { ownerPopup->IsOpen = true; });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Once the panel is live, the deferred open shows the parsed popup's child in the panel's popup root.");
        bool ownerShown = false;
        bool parsedShown = false;
        RunOnUIThread([&]()
        {
            auto ownedParent = xaml_media::VisualTreeHelper::GetParent(ownedButton);
            ownerShown = IsInOpenPopups(ownerPopup, panel->XamlRoot) && ownedParent != nullptr;
            parsedShown = parsedPopup->IsOpen && IsInOpenPopups(parsedPopup, panel->XamlRoot) && ownedParent != nullptr &&
                ControlHelper::AreSameObject(xaml_media::VisualTreeHelper::GetParent(parsedButton), ownedParent) && parsedButton->ActualWidth > 0;
        });
        VERIFY_IS_TRUE(ownerShown);
        VERIFY_IS_TRUE(parsedShown);

        LOG_OUTPUT(L"An element that is the child of an open popup cannot become the child of another popup.");
        HRESULT assignResult = S_OK;
        bool otherChildEmpty = false;
        bool stillOwned = false;
        {
            DisableErrorReportingScopeGuard disableErrorReporting;
            RunOnUIThread([&]()
            {
                auto otherPopup = ref new xaml_primitives::Popup();
                try
                {
                    otherPopup->Child = ownedButton;
                }
                catch (Platform::Exception^ e)
                {
                    assignResult = e->HResult;
                }
                otherChildEmpty = otherPopup->Child == nullptr;
                stillOwned = ControlHelper::AreSameObject(ownerPopup->Child, ownedButton) && IsInOpenPopups(ownerPopup, panel->XamlRoot);
            });
        }
        LOG_OUTPUT(L"  assignment result 0x%08x", assignResult);
        VERIFY_IS_TRUE(FAILED(assignResult));
        VERIFY_IS_TRUE(otherChildEmpty);
        VERIFY_IS_TRUE(stillOwned);

        LOG_OUTPUT(L"An implicit Button style added to the panel at runtime also restyles the open popup's child.");
        RunOnUIThread([&]()
        {
            wxaml_interop::TypeName buttonType = xaml_controls::Button::typeid;
            auto style = ref new xaml::Style(buttonType);
            style->Setters->Append(ref new xaml::Setter(xaml::FrameworkElement::WidthProperty, 137.0));
            panel->Resources->Insert(buttonType, style);
        });
        TestServices::WindowHelper->WaitForIdle();
        double panelButtonWidth = 0;
        double popupButtonWidth = 0;
        RunOnUIThread([&]()
        {
            panelButtonWidth = panelButton->ActualWidth;
            popupButtonWidth = ownedButton->ActualWidth;
        });
        VERIFY_ARE_EQUAL(137.0, panelButtonWidth);
        VERIFY_ARE_EQUAL(137.0, popupButtonWidth);

        LOG_OUTPUT(L"A popup with 3D depth set before it has a XamlRoot opens and lays out its child.");
        auto opened = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Opened);
        RunOnUIThread([&]()
        {
            depthPopup = ref new xaml_primitives::Popup();
            depthChild = CreateBorder(120, 50, mu::Colors::Blue);
            depthPopup->Child = depthChild;
            depthPopup->Translation = { 0, 0, 32 };
            depthPopup->XamlRoot = panel->XamlRoot;
            openedRegistration.Attach(depthPopup, ref new wf::EventHandler<Platform::Object^>([opened](Platform::Object^, Platform::Object^) { opened->Set(); }));
            depthPopup->IsOpen = true;
        });
        opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        bool depthShown = false;
        RunOnUIThread([&]()
        {
            depthShown = IsInOpenPopups(depthPopup, panel->XamlRoot) && depthChild->ActualWidth == 120 && depthChild->ActualHeight == 50;
        });
        VERIFY_IS_TRUE(depthShown);
    }

    void WindowedPopupCoverageIntegrationTests::VerifyUnloadingTopPopupIsSkippedByLightDismissChain()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        xaml_primitives::Popup^ lightDismissPopup = nullptr;
        xaml_primitives::Popup^ topPopup = nullptr;
        xaml_controls::Border^ topChild = nullptr;
        auto lightDismissClosedCount = std::make_shared<int>(0);
        auto topClosedCount = std::make_shared<int>(0);
        auto lightDismissClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto topClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto closeOnExit = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (topChild)
                    {
                        xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(topChild, nullptr);
                    }
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: clearing the implicit hide animation failed.");
            }
            ClosePopupsNoThrow({ topPopup, lightDismissPopup });
        });

        RunOnUIThread([&]()
        {
            lightDismissPopup = ref new xaml_primitives::Popup();
            lightDismissPopup->XamlRoot = root->XamlRoot;
            lightDismissPopup->IsLightDismissEnabled = true;
            lightDismissPopup->Child = CreateBorder(150, 80, mu::Colors::Red);
            xaml_automation::AutomationProperties::SetName(lightDismissPopup, ref new Platform::String(c_lightDismissPopupName));

            topPopup = ref new xaml_primitives::Popup();
            topPopup->XamlRoot = root->XamlRoot;
            topPopup->HorizontalOffset = 200;
            topPopup->VerticalOffset = 30;
            topChild = CreateBorder(120, 60, mu::Colors::Blue);
            topPopup->Child = topChild;
            xaml_automation::AutomationProperties::SetName(topPopup, ref new Platform::String(c_topPopupName));

            // A hide animation far longer than the test keeps the closed popup unloading until it is reopened.
            auto compositor = xaml_hosting::ElementCompositionPreview::GetElementVisual(topChild)->Compositor;
            auto hide = compositor->CreateScalarKeyFrameAnimation();
            hide->InsertKeyFrame(1.0f, 0.0f);
            hide->Duration = wf::TimeSpan{ 1000000000LL }; // 100 s
            hide->Target = L"Opacity";
            xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(topChild, hide);

            auto lightDismissCount = lightDismissClosedCount;
            auto topCount = topClosedCount;
            lightDismissClosed.Attach(lightDismissPopup, ref new wf::EventHandler<Platform::Object^>([lightDismissCount](Platform::Object^, Platform::Object^) { ++(*lightDismissCount); }));
            topClosed.Attach(topPopup, ref new wf::EventHandler<Platform::Object^>([topCount](Platform::Object^, Platform::Object^) { ++(*topCount); }));

            lightDismissPopup->IsOpen = true;
            topPopup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        // The popup root only has an automation peer (the light-dismiss element) while the topmost popup is light-dismiss.
        xaml::UIElement^ popupRoot = nullptr;
        bool peerWhileTopOpen = true;
        RunOnUIThread([&]()
        {
            popupRoot = dynamic_cast<xaml::UIElement^>(xaml_media::VisualTreeHelper::GetParent(lightDismissPopup->Child));
            peerWhileTopOpen = popupRoot && xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(popupRoot) != nullptr;
        });
        VERIFY_IS_NOT_NULL(popupRoot);
        if (!popupRoot)
        {
            return;
        }
        LOG_OUTPUT(L"While the newest popup is open and not light-dismiss, the popup root is not a light-dismiss element.");
        VERIFY_IS_FALSE(peerWhileTopOpen);

        RunOnUIThread([&]() { topPopup->IsOpen = false; });
        TestServices::WindowHelper->WaitForIdle();
        // Popup.cpp (CPopup::Close): the hide animation keeps the closed popup visible and in the open list, marked unloading.
        LOG_OUTPUT(L"The closed popup is kept visible for its hide animation.");
        VERIFY_IS_TRUE(TestServices::WindowHelper->IsKeepingVisible(topPopup));

        xaml_automation_peers::AutomationPeer^ popupRootPeer = nullptr;
        bool invokeWhileUnloading = false;
        int topClosedWhileUnloading = -1;
        RunOnUIThread([&]()
        {
            popupRootPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(popupRoot);
            invokeWhileUnloading = popupRootPeer && popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke) != nullptr;
            topClosedWhileUnloading = *topClosedCount;
        });
        LOG_OUTPUT(L"The closed popup raised Closed; while it unloads, the light-dismiss popup underneath is the topmost one.");
        VERIFY_ARE_EQUAL(1, topClosedWhileUnloading);
        VERIFY_IS_NOT_NULL(popupRootPeer);
        VERIFY_IS_TRUE(invokeWhileUnloading);
        if (!popupRootPeer)
        {
            return;
        }

        const auto flowsTo = GetLightDismissFlowsTo();
        VERIFY_IS_TRUE(flowsTo.found);
        VERIFY_ARE_EQUAL(1, flowsTo.length);
        VERIFY_ARE_EQUAL(std::wstring(c_lightDismissPopupName), flowsTo.firstName);

        LOG_OUTPUT(L"Invoke closes the light-dismiss popup under the unloading one.");
        RunOnUIThread([&]()
        {
            auto invoke = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            if (invoke)
            {
                invoke->Invoke();
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        bool lightDismissOpen = true;
        int lightDismissClosedAfterInvoke = -1;
        RunOnUIThread([&]()
        {
            lightDismissOpen = lightDismissPopup->IsOpen;
            lightDismissClosedAfterInvoke = *lightDismissClosedCount;
        });
        VERIFY_IS_FALSE(lightDismissOpen);
        VERIFY_ARE_EQUAL(1, lightDismissClosedAfterInvoke);

        LOG_OUTPUT(L"The unloading popup can be reopened; without the hide animation, closing it again raises Closed and leaves no open popup.");
        bool topReopened = false;
        RunOnUIThread([&]()
        {
            topPopup->IsOpen = true;
            topReopened = topPopup->IsOpen && xaml_media::VisualTreeHelper::GetParent(topChild) != nullptr;
            xaml_hosting::ElementCompositionPreview::SetImplicitHideAnimation(topChild, nullptr);
            topPopup->IsOpen = false;
            popupRootPeer = nullptr;
            popupRoot = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        unsigned int openCount = 1;
        int topClosedAtEnd = -1;
        RunOnUIThread([&]()
        {
            openCount = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(root->XamlRoot)->Size;
            topClosedAtEnd = *topClosedCount;
        });
        VERIFY_IS_TRUE(topReopened);
        VERIFY_ARE_EQUAL(2, topClosedAtEnd);
        VERIFY_ARE_EQUAL(0u, openCount);
    }

    void WindowedPopupCoverageIntegrationTests::VerifyLightDismissElementTargetsNewestLightDismissPopup()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        xaml_primitives::Popup^ olderPopup = nullptr;
        xaml_primitives::Popup^ newerPopup = nullptr;
        auto olderClosedCount = std::make_shared<int>(0);
        auto newerClosedCount = std::make_shared<int>(0);
        auto olderClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto newerClosed = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto closeOnExit = wil::scope_exit([&]() { ClosePopupsNoThrow({ newerPopup, olderPopup }); });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            olderPopup = ref new xaml_primitives::Popup();
            olderPopup->XamlRoot = root->XamlRoot;
            olderPopup->IsLightDismissEnabled = true;
            olderPopup->Child = CreateBorder(150, 80, mu::Colors::Red);
            xaml_automation::AutomationProperties::SetName(olderPopup, ref new Platform::String(c_olderLightDismissPopupName));

            newerPopup = ref new xaml_primitives::Popup();
            newerPopup->XamlRoot = root->XamlRoot;
            newerPopup->IsLightDismissEnabled = true;
            newerPopup->HorizontalOffset = 200;
            newerPopup->VerticalOffset = 30;
            newerPopup->Child = CreateBorder(120, 60, mu::Colors::Blue);
            xaml_automation::AutomationProperties::SetName(newerPopup, ref new Platform::String(c_newerLightDismissPopupName));

            auto olderCount = olderClosedCount;
            auto newerCount = newerClosedCount;
            olderClosed.Attach(olderPopup, ref new wf::EventHandler<Platform::Object^>([olderCount](Platform::Object^, Platform::Object^) { ++(*olderCount); }));
            newerClosed.Attach(newerPopup, ref new wf::EventHandler<Platform::Object^>([newerCount](Platform::Object^, Platform::Object^) { ++(*newerCount); }));

            olderPopup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { newerPopup->IsOpen = true; });
        TestServices::WindowHelper->WaitForIdle();

        xaml::UIElement^ popupRoot = nullptr;
        xaml_automation_peers::AutomationPeer^ popupRootPeer = nullptr;
        bool bothOpen = false;
        bool sameRoot = false;
        bool invokeOffered = false;
        RunOnUIThread([&]()
        {
            bothOpen = IsInOpenPopups(olderPopup, root->XamlRoot) && IsInOpenPopups(newerPopup, root->XamlRoot);
            popupRoot = dynamic_cast<xaml::UIElement^>(xaml_media::VisualTreeHelper::GetParent(newerPopup->Child));
            sameRoot = popupRoot && ControlHelper::AreSameObject(popupRoot, xaml_media::VisualTreeHelper::GetParent(olderPopup->Child));
            popupRootPeer = popupRoot ? xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(popupRoot) : nullptr;
            invokeOffered = popupRootPeer && popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke) != nullptr;
        });
        LOG_OUTPUT(L"Both light-dismiss popups are open under one popup root, whose peer is the invokable light-dismiss element.");
        VERIFY_IS_TRUE(bothOpen);
        VERIFY_IS_TRUE(sameRoot);
        VERIFY_IS_NOT_NULL(popupRootPeer);
        VERIFY_IS_TRUE(invokeOffered);
        if (!popupRootPeer)
        {
            return;
        }

        LOG_OUTPUT(L"The light-dismiss element flows only to the newest light-dismiss popup.");
        const auto flowsToNewer = GetLightDismissFlowsTo();
        VERIFY_IS_TRUE(flowsToNewer.found);
        VERIFY_ARE_EQUAL(1, flowsToNewer.length);
        VERIFY_ARE_EQUAL(std::wstring(c_newerLightDismissPopupName), flowsToNewer.firstName);

        LOG_OUTPUT(L"Invoke closes only the newest popup; the light-dismiss element then flows to the older one.");
        RunOnUIThread([&]()
        {
            auto invoke = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(popupRootPeer->GetPattern(xaml_automation_peers::PatternInterface::Invoke));
            if (invoke)
            {
                invoke->Invoke();
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        bool newerOpen = true;
        bool olderOpen = false;
        int newerClosedAfterInvoke = -1;
        int olderClosedAfterInvoke = -1;
        RunOnUIThread([&]()
        {
            newerOpen = newerPopup->IsOpen;
            olderOpen = olderPopup->IsOpen && IsInOpenPopups(olderPopup, root->XamlRoot);
            newerClosedAfterInvoke = *newerClosedCount;
            olderClosedAfterInvoke = *olderClosedCount;
        });
        VERIFY_IS_FALSE(newerOpen);
        VERIFY_ARE_EQUAL(1, newerClosedAfterInvoke);
        VERIFY_IS_TRUE(olderOpen);
        VERIFY_ARE_EQUAL(0, olderClosedAfterInvoke);

        const auto flowsToOlder = GetLightDismissFlowsTo();
        VERIFY_IS_TRUE(flowsToOlder.found);
        VERIFY_ARE_EQUAL(1, flowsToOlder.length);
        VERIFY_ARE_EQUAL(std::wstring(c_olderLightDismissPopupName), flowsToOlder.firstName);

        RunOnUIThread([&]()
        {
            popupRootPeer = nullptr;
            popupRoot = nullptr;
        });
    }

    void WindowedPopupCoverageIntegrationTests::VerifyHitTestScopedToOpenPopupFindsOnlyItsContent()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadCanvasRoot();
        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::Grid^ content = nullptr;
        xaml_controls::Border^ border = nullptr;
        auto closeOnExit = wil::scope_exit([&popup]() { ClosePopupsNoThrow({ popup }); });

        RunOnUIThread([&]()
        {
            popup = ref new xaml_primitives::Popup();
            popup->HorizontalOffset = 200;
            popup->VerticalOffset = 40;
            xaml_controls::Canvas::SetLeft(popup, 30);
            xaml_controls::Canvas::SetTop(popup, 20);
            content = ref new xaml_controls::Grid();
            content->Background = ref new xaml_media::SolidColorBrush(mu::Colors::Yellow);
            border = CreateBorder(120, 50, mu::Colors::Red);
            content->Children->Append(border);
            popup->Child = content;
            root->Children->Append(popup);
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        // The child covers x 230..350, y 60..110 in the window.
        const wf::Point inside(290, 85);
        const wf::Point swapped(85, 290);
        const wf::Point leftOfChild(220, 85);

        LOG_OUTPUT(L"Inside the child: the popup content is found, the main tree under it is not.");
        auto hit = HitTestScopedTo(inside, popup, content, border, root);
        VERIFY_IS_TRUE(hit.hasBorder);
        VERIFY_IS_TRUE(hit.hasContent);
        VERIFY_IS_FALSE(hit.hasRoot);

        LOG_OUTPUT(L"Outside the child (only the main tree is there): nothing is found.");
        hit = HitTestScopedTo(leftOfChild, popup, content, border, root);
        VERIFY_ARE_EQUAL(0u, hit.count);
        hit = HitTestScopedTo(swapped, popup, content, border, root);
        VERIFY_ARE_EQUAL(0u, hit.count);

        LOG_OUTPUT(L"Light-dismiss popup with an overlay: the child is still found; under the overlay outside the child neither popup content nor the main tree is reported.");
        RunOnUIThread([&]()
        {
            popup->IsOpen = false;
            popup->IsLightDismissEnabled = true;
            popup->LightDismissOverlayMode = xaml_controls::LightDismissOverlayMode::On;
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        bool reopenedLightDismiss = false;
        RunOnUIThread([&]() { reopenedLightDismiss = popup->IsOpen && popup->IsLightDismissEnabled; });
        VERIFY_IS_TRUE(reopenedLightDismiss);
        hit = HitTestScopedTo(inside, popup, content, border, root);
        VERIFY_IS_TRUE(hit.hasBorder);
        VERIFY_IS_TRUE(hit.hasContent);
        VERIFY_IS_FALSE(hit.hasRoot);
        for (const auto& outside : { leftOfChild, swapped })
        {
            hit = HitTestScopedTo(outside, popup, content, border, root);
            // Unlike the non-light-dismiss popup above (0 elements), the light-dismiss layer is reported there.
            VERIFY_IS_GREATER_THAN(hit.count, 0u);
            VERIFY_IS_FALSE(hit.hasBorder);
            VERIFY_IS_FALSE(hit.hasContent);
            VERIFY_IS_FALSE(hit.hasRoot);
        }

        LOG_OUTPUT(L"Once the popup is closed, nothing is found at the child position either.");
        RunOnUIThread([&]() { popup->IsOpen = false; });
        TestServices::WindowHelper->WaitForIdle();
        hit = HitTestScopedTo(inside, popup, content, border, root);
        VERIFY_ARE_EQUAL(0u, hit.count);
    }

} } } } } } }
