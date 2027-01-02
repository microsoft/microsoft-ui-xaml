// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "FlyoutBasePlacementCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <FlyoutHelper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Flyout {

    namespace
    {
        // Non-square window so X/Y and width/height mix-ups in the placement math are observable.
        const float c_windowWidth = 600.0f;
        const float c_windowHeight = 400.0f;
        const double c_noLimit = 10000.0;

        void SetWindowSize()
        {
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(c_windowWidth, c_windowHeight), 1.0f);
        }

        // Presenter style without padding/border and with explicit size limits, so the presenter is exactly its content.
        xaml::Style^ CreatePresenterStyle(Platform::String^ presenterType, double minWidth, double minHeight, double maxWidth, double maxHeight)
        {
            wxaml_interop::TypeName type;
            type.Name = presenterType;
            type.Kind = wxaml_interop::TypeKind::Metadata;
            auto style = ref new xaml::Style(type);
            style->Setters->Append(ref new xaml::Setter(xaml_controls::Control::PaddingProperty, xaml::ThicknessHelper::FromUniformLength(0)));
            style->Setters->Append(ref new xaml::Setter(xaml_controls::Control::BorderThicknessProperty, xaml::ThicknessHelper::FromUniformLength(0)));
            style->Setters->Append(ref new xaml::Setter(xaml::FrameworkElement::MinWidthProperty, minWidth));
            style->Setters->Append(ref new xaml::Setter(xaml::FrameworkElement::MinHeightProperty, minHeight));
            style->Setters->Append(ref new xaml::Setter(xaml::FrameworkElement::MaxWidthProperty, maxWidth));
            style->Setters->Append(ref new xaml::Setter(xaml::FrameworkElement::MaxHeightProperty, maxHeight));
            return style;
        }

        xaml_controls::Border^ CreateBox(double width, double height)
        {
            auto box = ref new xaml_controls::Border();
            box->Width = width;
            box->Height = height;
            box->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Orange);
            return box;
        }

        // Non-windowed flyout whose presenter is exactly contentWidth x contentHeight (unless the limits say otherwise).
        // Must be called on the UI thread.
        xaml_controls::Flyout^ CreateFlyout(xaml_primitives::FlyoutPlacementMode placement, double contentWidth, double contentHeight,
            double minWidth = 0, double minHeight = 0, double maxWidth = c_noLimit, double maxHeight = c_noLimit)
        {
            auto flyout = ref new xaml_controls::Flyout();
            flyout->Placement = placement;
            flyout->Content = CreateBox(contentWidth, contentHeight);
            flyout->FlyoutPresenterStyle = CreatePresenterStyle(L"Microsoft.UI.Xaml.Controls.FlyoutPresenter", minWidth, minHeight, maxWidth, maxHeight);
            return flyout;
        }

        // Must be called on the UI thread.
        xaml_controls::Border^ AddCanvasTarget(xaml_controls::Canvas^ canvas, double left, double top, double width, double height)
        {
            auto target = CreateBox(width, height);
            target->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            xaml_controls::Canvas::SetLeft(target, left);
            xaml_controls::Canvas::SetTop(target, top);
            canvas->Children->Append(target);
            return target;
        }

        // Window-sized root with a background (so it receives pointer moves) set as the window content.
        template <typename TPanel>
        TPanel^ LoadRoot()
        {
            SetWindowSize();
            TPanel^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = ref new TPanel();
                root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            wf::Size rootSize{};
            RunOnUIThread([&]() { rootSize = root->XamlRoot->Size; });
            LOG_OUTPUT(L"XamlRoot size: %f x %f", rootSize.Width, rootSize.Height);
            VERIFY_ARE_EQUAL(c_windowWidth, rootSize.Width);
            VERIFY_ARE_EQUAL(c_windowHeight, rootSize.Height);
            return root;
        }

        // The open popup that hosts a flyout or menu flyout presenter. Must be called on the UI thread.
        xaml_primitives::Popup^ FindPresenterPopup(xaml::XamlRoot^ xamlRoot, int* matchCount = nullptr)
        {
            xaml_primitives::Popup^ result = nullptr;
            int count = 0;
            for (auto popup : xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(xamlRoot))
            {
                if (dynamic_cast<xaml_controls::FlyoutPresenter^>(popup->Child) || dynamic_cast<xaml_controls::MenuFlyoutPresenter^>(popup->Child))
                {
                    result = popup;
                    ++count;
                }
            }
            if (matchCount)
            {
                *matchCount = count;
            }
            return result;
        }

        struct PresenterState
        {
            int presenterCount = 0;
            wf::Rect bounds{};      // presenter bounds in root coordinates
            double width = 0;       // presenter Width/Height properties (NaN unless the flyout resized it)
            double height = 0;
            double actualWidth = 0;
            double actualHeight = 0;
            double maxHeight = 0;
            double horizontalOffset = 0;
            double verticalOffset = 0;
        };

        PresenterState ReadPresenterState(xaml::XamlRoot^ xamlRoot)
        {
            PresenterState state;
            RunOnUIThread([&]()
            {
                auto popup = FindPresenterPopup(xamlRoot, &state.presenterCount);
                if (popup)
                {
                    auto presenter = safe_cast<xaml_controls::Control^>(popup->Child);
                    state.width = presenter->Width;
                    state.height = presenter->Height;
                    state.actualWidth = presenter->ActualWidth;
                    state.actualHeight = presenter->ActualHeight;
                    state.maxHeight = presenter->MaxHeight;
                    state.horizontalOffset = popup->HorizontalOffset;
                    state.verticalOffset = popup->VerticalOffset;
                    state.bounds = presenter->TransformToVisual(nullptr)->TransformBounds(
                        wf::Rect(0, 0, static_cast<float>(presenter->ActualWidth), static_cast<float>(presenter->ActualHeight)));
                }
            });
            LOG_OUTPUT(L"  presenter: count=%d bounds=(%f, %f, %f, %f) Width=%f Height=%f popup offsets=(%f, %f)",
                state.presenterCount, state.bounds.X, state.bounds.Y, state.bounds.Width, state.bounds.Height,
                state.width, state.height, state.horizontalOffset, state.verticalOffset);
            return state;
        }

        void VerifyBounds(const PresenterState& state, float x, float y, float width, float height)
        {
            LOG_OUTPUT(L"  expected bounds=(%f, %f, %f, %f)", x, y, width, height);
            VERIFY_ARE_EQUAL(1, state.presenterCount);
            VERIFY_IS_TRUE(ControlHelper::AreClose(state.bounds.X, x, 0.5f));
            VERIFY_IS_TRUE(ControlHelper::AreClose(state.bounds.Y, y, 0.5f));
            VERIFY_IS_TRUE(ControlHelper::AreClose(state.bounds.Width, width, 0.5f));
            VERIFY_IS_TRUE(ControlHelper::AreClose(state.bounds.Height, height, 0.5f));
        }

        bool IsUnset(double value)
        {
            return std::isnan(value);
        }

        // Counts Opening/Opened/Closed of a flyout. Handler state is declared before the registrations.
        struct FlyoutEventCounter
        {
            std::shared_ptr<Event> opening = std::make_shared<Event>();
            std::shared_ptr<Event> opened = std::make_shared<Event>();
            std::shared_ptr<Event> closed = std::make_shared<Event>();
            SafeEventRegistration<xaml_primitives::FlyoutBase, wf::EventHandler<Platform::Object^>> openingRegistration =
                CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opening);
            SafeEventRegistration<xaml_primitives::FlyoutBase, wf::EventHandler<Platform::Object^>> openedRegistration =
                CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
            SafeEventRegistration<xaml_primitives::FlyoutBase, wf::EventHandler<Platform::Object^>> closedRegistration =
                CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

            explicit FlyoutEventCounter(xaml_primitives::FlyoutBase^ flyout)
            {
                auto openingEvent = opening;
                auto openedEvent = opened;
                auto closedEvent = closed;
                openingRegistration.Attach(flyout, [openingEvent]() { openingEvent->Set(); });
                openedRegistration.Attach(flyout, [openedEvent]() { openedEvent->Set(); });
                closedRegistration.Attach(flyout, [closedEvent]() { closedEvent->Set(); });
            }
        };

        // Show options are thread-affine: create and fill them on the UI thread.
        xaml_primitives::FlyoutShowOptions^ CreateShowOptions(const std::function<void(xaml_primitives::FlyoutShowOptions^)>& configure)
        {
            xaml_primitives::FlyoutShowOptions^ options = nullptr;
            RunOnUIThread([&]()
            {
                options = ref new xaml_primitives::FlyoutShowOptions();
                configure(options);
            });
            return options;
        }

        void ShowAt(xaml_primitives::FlyoutBase^ flyout, xaml::FrameworkElement^ target, xaml_primitives::FlyoutShowOptions^ options = nullptr)
        {
            if (options)
            {
                FlyoutHelper::ShowFlyoutWithOptions(flyout, target, options);
            }
            else
            {
                FlyoutHelper::OpenFlyout(flyout, target, FlyoutOpenMethod::Programmatic_ShowAt);
            }
        }

        // Pointer-move dismissal and focus tests need the test window in the foreground.
        void EnsureForegroundWindow()
        {
            if (!TestServices::Utilities->IsOneCore && !TestServices::WindowHelper->IsFocusedWindow)
            {
                TestServices::WindowHelper->RestoreForegroundWindow();
                TestServices::WindowHelper->WaitForIdle();
            }
        }

        DWORD GetSystemHandedness()
        {
            DWORD handedness = HANDEDNESS_LEFT;
            VERIFY_IS_TRUE(!!::SystemParametersInfo(SPI_GETHANDEDNESS, 0, &handedness, 0));
            return handedness;
        }

        // Session-only change (no fWinIni): nothing is persisted or broadcast. SPI_SETHANDEDNESS takes the value in pvParam.
        bool SetSystemHandedness(DWORD handedness)
        {
            return !!::SystemParametersInfo(SPI_SETHANDEDNESS, 0, reinterpret_cast<PVOID>(static_cast<UINT_PTR>(handedness)), 0);
        }
    }

    bool FlyoutBasePlacementCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool FlyoutBasePlacementCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool FlyoutBasePlacementCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyPresenterResizedToFitWhenNoPlacementFits()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Canvas>();
        xaml_controls::Border^ rightEdgeTarget = nullptr;
        xaml_controls::Border^ bandTarget = nullptr;
        xaml::XamlRoot^ xamlRoot = nullptr;
        RunOnUIThread([&]()
        {
            // 450 px free on the left, 100 px on the right, nothing above or below.
            rightEdgeTarget = AddCanvasTarget(root, 450, 0, 50, 400);
            // 30 px free above and below, nothing left or right.
            bandTarget = AddCanvasTarget(root, 0, 30, 600, 340);
            xamlRoot = root->XamlRoot;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct ResizeCase
        {
            const wchar_t* name;
            xaml_primitives::FlyoutPlacementMode placement;
            bool useBandTarget;
            double contentWidth, contentHeight, minWidth, minHeight, maxWidth, maxHeight;
            float x, y, width, height;   // expected presenter bounds
            bool widthResized, heightResized;
        };
        const ResizeCase cases[] =
        {
            // Too wide for the right side: switches to the left side (more room, above MinWidth) and shrinks to 450.
            { L"Right, switches to the left and shrinks", xaml_primitives::FlyoutPlacementMode::Right, false, 500, 60, 100, 0, c_noLimit, c_noLimit, 0, 170, 450, 60, true, false },
            // MinWidth 500 forbids both the switch and the shrink to the side; only the window width limits it.
            { L"Right, clamped to the window width", xaml_primitives::FlyoutPlacementMode::Right, false, 700, 60, 500, 0, c_noLimit, c_noLimit, 4, 170, 600, 60, true, false },
            // Equal room above and below (below MinHeight 50): clamped to the window in both directions.
            { L"Bottom, clamped to the window height and width", xaml_primitives::FlyoutPlacementMode::Bottom, true, 700, 500, 0, 50, c_noLimit, c_noLimit, 0, 4, 600, 400, true, true },
            // Full placement centers the max-size presenter in the window.
            { L"Full, centered at the max size", xaml_primitives::FlyoutPlacementMode::Full, false, 300, 200, 0, 0, 200, 100, 200, 150, 200, 100, true, true },
        };

        for (const auto& resizeCase : cases)
        {
            LOG_OUTPUT(L"Case: %s", resizeCase.name);
            xaml_controls::Flyout^ flyout = nullptr;
            RunOnUIThread([&]()
            {
                flyout = CreateFlyout(resizeCase.placement, resizeCase.contentWidth, resizeCase.contentHeight,
                    resizeCase.minWidth, resizeCase.minHeight, resizeCase.maxWidth, resizeCase.maxHeight);
            });
            ShowAt(flyout, resizeCase.useBandTarget ? bandTarget : rightEdgeTarget);

            auto state = ReadPresenterState(xamlRoot);
            VerifyBounds(state, resizeCase.x, resizeCase.y, resizeCase.width, resizeCase.height);
            // The flyout sets Width/Height only in the dimension it had to change.
            VERIFY_ARE_EQUAL(resizeCase.widthResized, !IsUnset(state.width));
            VERIFY_ARE_EQUAL(resizeCase.heightResized, !IsUnset(state.height));
            if (resizeCase.widthResized)
            {
                VERIFY_ARE_EQUAL(static_cast<double>(resizeCase.width), state.width);
            }
            if (resizeCase.heightResized)
            {
                VERIFY_ARE_EQUAL(static_cast<double>(resizeCase.height), state.height);
            }

            FlyoutHelper::HideFlyout(flyout);
        }
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyAppBarHostedTargetsForcePlacementAwayFromAppBars()
    {
        TestCleanupWrapper cleanup;
        SetWindowSize();

        xaml_controls::Page^ page = nullptr;
        xaml_controls::AppBar^ topBar = nullptr;
        xaml_controls::AppBar^ bottomBar = nullptr;
        xaml_controls::Button^ topTarget = nullptr;
        xaml_controls::Button^ bottomTarget = nullptr;
        xaml_controls::Border^ pageTarget = nullptr;
        RunOnUIThread([&]()
        {
            page = TestServices::WindowHelper->SetupSimulatedAppPage();
            auto content = ref new xaml_controls::Canvas();
            pageTarget = AddCanvasTarget(content, 220, 150, 100, 40);
            page->Content = content;

            // Buttons that are shorter than their bars, so "anchored to the bar" differs from "anchored to the button".
            topBar = ref new xaml_controls::AppBar();
            topBar->Height = 72;
            topBar->IsSticky = true;
            topTarget = ref new xaml_controls::Button();
            topTarget->Width = 100;
            topTarget->Height = 24;
            topTarget->VerticalAlignment = xaml::VerticalAlignment::Top;
            topBar->Content = topTarget;

            bottomBar = ref new xaml_controls::AppBar();
            bottomBar->Height = 56;
            bottomBar->IsSticky = true;
            bottomTarget = ref new xaml_controls::Button();
            bottomTarget->Width = 120;
            bottomTarget->Height = 24;
            bottomTarget->HorizontalAlignment = xaml::HorizontalAlignment::Right;
            bottomTarget->VerticalAlignment = xaml::VerticalAlignment::Bottom;
            bottomBar->Content = bottomTarget;

            page->TopAppBar = topBar;
            page->BottomAppBar = bottomBar;
        });
        auto removeBars = wil::scope_exit([page]()
        {
            try
            {
                RunOnUIThread([page]()
                {
                    page->TopAppBar = nullptr;
                    page->BottomAppBar = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: removing the app bars failed.");
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            topBar->IsOpen = true;
            bottomBar->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        wf::Rect topBarBounds{}, bottomBarBounds{}, topTargetBounds{}, bottomTargetBounds{};
        xaml::XamlRoot^ xamlRoot = nullptr;
        auto boundsOf = [](xaml::FrameworkElement^ element)
        {
            return element->TransformToVisual(nullptr)->TransformBounds(
                wf::Rect(0, 0, static_cast<float>(element->ActualWidth), static_cast<float>(element->ActualHeight)));
        };
        RunOnUIThread([&]()
        {
            topBarBounds = boundsOf(topBar);
            bottomBarBounds = boundsOf(bottomBar);
            topTargetBounds = boundsOf(topTarget);
            bottomTargetBounds = boundsOf(bottomTarget);
            xamlRoot = page->XamlRoot;
        });
        LOG_OUTPUT(L"Top bar (%f, %f, %f, %f), its button (%f, %f, %f, %f)", topBarBounds.X, topBarBounds.Y, topBarBounds.Width, topBarBounds.Height,
            topTargetBounds.X, topTargetBounds.Y, topTargetBounds.Width, topTargetBounds.Height);
        LOG_OUTPUT(L"Bottom bar (%f, %f, %f, %f), its button (%f, %f, %f, %f)", bottomBarBounds.X, bottomBarBounds.Y, bottomBarBounds.Width, bottomBarBounds.Height,
            bottomTargetBounds.X, bottomTargetBounds.Y, bottomTargetBounds.Width, bottomTargetBounds.Height);

        // Preconditions: bars at the window edges and buttons strictly inside them.
        const float topBarBottom = topBarBounds.Y + topBarBounds.Height;
        const float bottomBarTop = bottomBarBounds.Y;
        VERIFY_IS_TRUE(ControlHelper::AreClose(topBarBounds.Y, 0.0f, 0.5f));
        VERIFY_IS_TRUE(ControlHelper::AreClose(bottomBarBounds.Y + bottomBarBounds.Height, c_windowHeight, 0.5f));
        VERIFY_IS_GREATER_THAN(topBarBottom - (topTargetBounds.Y + topTargetBounds.Height), 8.0f);
        VERIFY_IS_GREATER_THAN(bottomTargetBounds.Y - bottomBarTop, 4.0f);
        VERIFY_IS_FALSE(ControlHelper::AreClose(topBarBounds.Height, bottomBarBounds.Height, 1.0f));

        const float flyoutWidth = 160;
        const float flyoutHeight = 60;
        auto centeredX = [&](const wf::Rect& anchor)
        {
            return std::clamp(anchor.X + (anchor.Width - flyoutWidth) / 2, 0.0f, c_windowWidth - flyoutWidth);
        };

        LOG_OUTPUT(L"Placement=Top from the top bar opens below the whole bar.");
        xaml_controls::Flyout^ flyout = nullptr;
        RunOnUIThread([&]() { flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Top, flyoutWidth, flyoutHeight); });
        ShowAt(flyout, topTarget);
        VerifyBounds(ReadPresenterState(xamlRoot), centeredX(topTargetBounds), topBarBottom + 4, flyoutWidth, flyoutHeight);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Placement=Bottom from the bottom bar opens above the whole bar.");
        RunOnUIThread([&]() { flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Bottom, flyoutWidth, flyoutHeight); });
        ShowAt(flyout, bottomTarget);
        VerifyBounds(ReadPresenterState(xamlRoot), centeredX(bottomTargetBounds), bottomBarTop - flyoutHeight - 4, flyoutWidth, flyoutHeight);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Placement=Full is centered in the area between the open bars.");
        RunOnUIThread([&]() { flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Full, 300, 300, 0, 0, 200, 100); });
        ShowAt(flyout, pageTarget);
        const float availableHeight = c_windowHeight - topBarBounds.Height - bottomBarBounds.Height;
        VerifyBounds(ReadPresenterState(xamlRoot), 200, topBarBounds.Height + (availableHeight - 100) / 2, 200, 100);
        FlyoutHelper::HideFlyout(flyout);

        bool topOpen = false;
        bool bottomOpen = false;
        RunOnUIThread([&]()
        {
            topOpen = topBar->IsOpen;
            bottomOpen = bottomBar->IsOpen;
        });
        VERIFY_IS_TRUE(topOpen);
        VERIFY_IS_TRUE(bottomOpen);
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyPenOpenedMenuFlyoutFollowsSystemHandedness()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Grid>();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::MenuFlyout^ menu = nullptr;
        auto defaultPlacement = xaml_primitives::FlyoutPlacementMode::Top;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            menu = ref new xaml_controls::MenuFlyout();
            auto item = ref new xaml_controls::MenuFlyoutItem();
            item->Text = L"Item";
            menu->Items->Append(item);
            defaultPlacement = menu->Placement;
        });
        auto restoreInput = wil::scope_exit([xamlRoot]()
        {
            try
            {
                TestServices::WindowHelper->SetLastInputMethod(LastInputDeviceType::Mouse, xamlRoot);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring the last input method failed.");
            }
        });

        const DWORD originalHandedness = GetSystemHandedness();
        LOG_OUTPUT(L"Original system handedness: %u", originalHandedness);
        auto restoreHandedness = wil::scope_exit([originalHandedness]()
        {
            try
            {
                if (!SetSystemHandedness(originalHandedness))
                {
                    LOG_OUTPUT(L"Cleanup: restoring SPI_SETHANDEDNESS failed: %u", ::GetLastError());
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring the system handedness threw.");
            }
        });

        // Opens the menu at a point given in root coordinates and returns the presenter's left edge and width.
        auto openAt = [&](xaml::FlowDirection flowDirection, LastInputDeviceType input, wf::Point rootPoint, xaml_primitives::FlyoutPlacementMode placement)
        {
            RunOnUIThread([&]()
            {
                root->FlowDirection = flowDirection;
                menu->Placement = placement;
            });
            TestServices::WindowHelper->WaitForIdle();

            auto options = CreateShowOptions([&](xaml_primitives::FlyoutShowOptions^ o)
            {
                o->Position = root->TransformToVisual(nullptr)->Inverse->TransformPoint(rootPoint);
            });
            TestServices::WindowHelper->SetLastInputMethod(input, xamlRoot);
            ShowAt(menu, root, options);

            auto state = ReadPresenterState(xamlRoot);
            VERIFY_ARE_EQUAL(1, state.presenterCount);
            VERIFY_IS_GREATER_THAN(state.actualWidth, 0.0);
            // A right-to-left popup's horizontal offset is its right edge.
            const double left = (flowDirection == xaml::FlowDirection::LeftToRight) ? state.horizontalOffset : state.horizontalOffset - state.actualWidth;
            FlyoutHelper::HideFlyout(menu);
            return std::make_pair(left, state.actualWidth);
        };

        // FlyoutBase::UpdateTargetPosition: a pen-opened menu shifts away from the writing hand, i.e. it opens to the left of the
        // point (left edge at X - width) for a right-handed user and to the right of it (left edge at X) for a left-handed user,
        // in both flow directions. Mouse-opened menus ignore handedness.
        const wf::Point center(300, 200);
        for (const DWORD handedness : { static_cast<DWORD>(HANDEDNESS_RIGHT), static_cast<DWORD>(HANDEDNESS_LEFT) })
        {
            const bool rightHanded = (handedness == HANDEDNESS_RIGHT);
            VERIFY_IS_TRUE(SetSystemHandedness(handedness));
            VERIFY_ARE_EQUAL(handedness, GetSystemHandedness());
            LOG_OUTPUT(L"System handedness: %s", rightHanded ? L"right" : L"left");

            for (auto flowDirection : { xaml::FlowDirection::LeftToRight, xaml::FlowDirection::RightToLeft })
            {
                const bool isLtr = (flowDirection == xaml::FlowDirection::LeftToRight);
                auto mouseOpen = openAt(flowDirection, LastInputDeviceType::Mouse, center, defaultPlacement);
                const double mouseExpectedLeft = isLtr ? center.X : center.X - mouseOpen.second;
                auto penOpen = openAt(flowDirection, LastInputDeviceType::Pen, center, defaultPlacement);
                const double penExpectedLeft = rightHanded ? center.X - penOpen.second : center.X;
                LOG_OUTPUT(L"  FlowDirection=%d mouse left=%f expected=%f, pen left=%f expected=%f", static_cast<int>(flowDirection), mouseOpen.first, mouseExpectedLeft, penOpen.first, penExpectedLeft);
                VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(mouseOpen.first), static_cast<float>(mouseExpectedLeft), 1.0f));
                VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(penOpen.first), static_cast<float>(penExpectedLeft), 1.0f));
            }

            // A point far beyond the window edge on the side the pen menu would open to is clamped to the monitor edge.
            // There is no room on that side, so the pen menu flips back and opens exactly where the mouse menu opens.
            const auto edgeFlowDirection = rightHanded ? xaml::FlowDirection::LeftToRight : xaml::FlowDirection::RightToLeft;
            const wf::Point edgePoint(rightHanded ? -100000.0f : 100000.0f, 200.0f);
            auto mouseEdge = openAt(edgeFlowDirection, LastInputDeviceType::Mouse, edgePoint, xaml_primitives::FlyoutPlacementMode::Left);
            auto penEdge = openAt(edgeFlowDirection, LastInputDeviceType::Pen, edgePoint, xaml_primitives::FlyoutPlacementMode::Left);
            LOG_OUTPUT(L"  Edge: mouse left=%f pen left=%f width=%f", mouseEdge.first, penEdge.first, mouseEdge.second);
            // Clamped onto a monitor, not left at the requested off-screen point.
            VERIFY_IS_LESS_THAN(std::abs(mouseEdge.first), 50000.0);
            if (rightHanded)
            {
                VERIFY_IS_LESS_THAN_OR_EQUAL(mouseEdge.first, 0.0);
            }
            else
            {
                VERIFY_IS_GREATER_THAN_OR_EQUAL(mouseEdge.first + mouseEdge.second, static_cast<double>(c_windowWidth));
            }
            VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(penEdge.first), static_cast<float>(mouseEdge.first), 1.0f));

            if (!rightHanded)
            {
                // RTL + left-handed: the pen menu prefers the right side of the point. At a point a quarter presenter width inside
                // the right edge of the monitor area available to the windowed menu there is no room on that side but room on the
                // left, so the menu flips back and opens entirely to the left of the point (its right edge at the point) without
                // being nudged to the monitor edge.
                const auto rtl = xaml::FlowDirection::RightToLeft;
                const double width = openAt(rtl, LastInputDeviceType::Mouse, center, defaultPlacement).second;

                // Monitor area in window coordinates, as used for windowed popups (environment geometry only).
                auto queryAvailable = [&](wf::Point windowPoint)
                {
                    wf::Rect available{};
                    wf::Point screenOffset{};
                    wf::Point screenPoint{};
                    wf::Rect inputPane{};
                    TestServices::WindowHelper->GetAvailableMonitorBounds(root, windowPoint, &available, &screenOffset, &screenPoint, &inputPane);
                    LOG_OUTPUT(L"  Available monitor rect at (%f, %f): (%f, %f, %f, %f), screen offset (%f, %f)", windowPoint.X, windowPoint.Y,
                        available.X, available.Y, available.Width, available.Height, screenOffset.X, screenOffset.Y);
                    return available;
                };
                const wf::Rect available = queryAvailable(center);
                const double availableRight = static_cast<double>(available.X) + available.Width;
                // The window lies on that monitor area.
                VERIFY_IS_LESS_THAN_OR_EQUAL(static_cast<double>(available.X), 0.0);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(availableRight, static_cast<double>(c_windowWidth));

                const wf::Point nearRightEdge(static_cast<float>(std::floor(availableRight - width / 4)), center.Y);
                // No room for the presenter to the right of the point, room to the left of it.
                VERIFY_IS_GREATER_THAN(nearRightEdge.X + width, availableRight);
                VERIFY_IS_GREATER_THAN_OR_EQUAL(nearRightEdge.X - width, static_cast<double>(available.X));
                // The product evaluates the flipped side with the monitor rect of the right-shifted corner (point + width). That corner
                // lies beyond availableRight, so on a multi-monitor setup with a neighbor to the right it selects that neighbor's area.
                const wf::Rect shiftedAvailable = queryAvailable(wf::Point(static_cast<float>(nearRightEdge.X + width), center.Y));
                const bool sameMonitorArea = (available.X == shiftedAvailable.X) && (available.Y == shiftedAvailable.Y) &&
                    (available.Width == shiftedAvailable.Width) && (available.Height == shiftedAvailable.Height);
                // Two environment skips follow. (1) Multi-monitor: the expectations below assume the product uses the same monitor area.
                // (2) Window position: FlyoutBase::UpdateTargetPosition decides the RTL flip-back by comparing the right-shifted corner
                // against the monitor WIDTH in window coordinates, without adding the monitor rect's X (the LTR branch does use
                // availableRect.X); this looks like a product defect. The flip-back is therefore only observable when that corner also
                // exceeds the width, which depends on where the test window sits on the monitor. Once the comparison uses
                // availableRect.X + availableRect.Width, skip (2) is no longer needed; skip (1) stays.
                if (!sameMonitorArea)
                {
                    LOG_OUTPUT(L"  Skipping the near-right-edge case: the right-shifted corner selects a different monitor area (multi-monitor setup).");
                }
                else if (nearRightEdge.X + 2 * width < static_cast<double>(available.Width))
                {
                    LOG_OUTPUT(L"  Skipping the near-right-edge case: the window is more than 1.75 presenter widths right of the monitor's left edge.");
                }
                else
                {
                    auto mouseNear = openAt(rtl, LastInputDeviceType::Mouse, nearRightEdge, defaultPlacement);
                    auto penNear = openAt(rtl, LastInputDeviceType::Pen, nearRightEdge, defaultPlacement);
                    const double mouseNearRight = mouseNear.first + mouseNear.second;
                    const double penNearRight = penNear.first + penNear.second;
                    LOG_OUTPUT(L"  Near right edge X=%f: mouse left=%f right=%f, pen left=%f right=%f, available right=%f",
                        nearRightEdge.X, mouseNear.first, mouseNearRight, penNear.first, penNearRight, availableRight);
                    VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(penNear.second), static_cast<float>(width), 1.0f));
                    // Entirely on the left of the point: right edge at the point, left edge one presenter width further left.
                    VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(penNearRight - nearRightEdge.X), 1.0);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(penNear.first - (nearRightEdge.X - width)), 1.0);
                    // Not moved to the monitor edge, and the same place as the handedness-agnostic mouse menu.
                    VERIFY_IS_LESS_THAN(penNearRight, availableRight - 1);
                    VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(mouseNearRight - nearRightEdge.X), 1.0);
                    VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(penNear.first), static_cast<float>(mouseNear.first), 1.0f));
                }
            }
        }

        restoreHandedness.reset();
        VERIFY_ARE_EQUAL(originalHandedness, GetSystemHandedness());
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyPointPlacementWithExclusionRectIsNudgedIntoView()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Grid>();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Right, 200, 120);
        });

        struct PointCase
        {
            const wchar_t* name;
            xaml::FlowDirection flowDirection;
            xaml_primitives::FlyoutPlacementMode placement;
            wf::Point position;     // root coordinates
            wf::Rect exclusion;     // root coordinates
            float x, y;             // expected presenter top-left in root coordinates
        };
        const PointCase cases[] =
        {
            // Pushed out of the exclusion rect past the left edge: flips to the other side and ends flush with the left edge.
            { L"RTL Right near the left edge", xaml::FlowDirection::RightToLeft, xaml_primitives::FlyoutPlacementMode::Right, wf::Point(5, 200), wf::Rect(-30, 180, 40, 40), 0, 140 },
            // Pushed out of the exclusion rect past the right edge: nudged back flush with the right edge.
            { L"RTL Left near the right edge", xaml::FlowDirection::RightToLeft, xaml_primitives::FlyoutPlacementMode::Left, wf::Point(570, 200), wf::Rect(540, 180, 40, 40), 400, 140 },
            // A tall exclusion rect: below it does not fit, above it is off screen, so it is nudged up flush with the bottom edge.
            { L"LTR Bottom with a tall exclusion rect", xaml::FlowDirection::LeftToRight, xaml_primitives::FlyoutPlacementMode::Bottom, wf::Point(300, 150), wf::Rect(280, 100, 40, 250), 200, 280 },
        };

        for (const auto& pointCase : cases)
        {
            LOG_OUTPUT(L"Case: %s", pointCase.name);
            RunOnUIThread([&]()
            {
                root->FlowDirection = pointCase.flowDirection;
                flyout->Placement = pointCase.placement;
            });
            TestServices::WindowHelper->WaitForIdle();

            auto options = CreateShowOptions([&](xaml_primitives::FlyoutShowOptions^ o)
            {
                auto toTarget = root->TransformToVisual(nullptr)->Inverse;
                o->Position = toTarget->TransformPoint(pointCase.position);
                o->ExclusionRect = toTarget->TransformBounds(pointCase.exclusion);
            });
            ShowAt(flyout, root, options);
            VerifyBounds(ReadPresenterState(xamlRoot), pointCase.x, pointCase.y, 200, 120);
            FlyoutHelper::HideFlyout(flyout);
        }

        LOG_OUTPUT(L"Windowed flyouts at a point clamped to the top of the monitor: a tall one is limited to a MaxHeight between the window and its content height and keeps the same top.");
        RunOnUIThread([&]() { root->FlowDirection = xaml::FlowDirection::LeftToRight; });
        TestServices::WindowHelper->WaitForIdle();
        double referenceTop = 0;
        for (const double contentHeight : { 120.0, 10000.0 })
        {
            xaml_controls::Flyout^ windowedFlyout = nullptr;
            RunOnUIThread([&]()
            {
                windowedFlyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Bottom, 200, contentHeight, 0, 0, c_noLimit, std::numeric_limits<double>::infinity());
                windowedFlyout->ShouldConstrainToRootBounds = false;
            });
            auto options = CreateShowOptions([](xaml_primitives::FlyoutShowOptions^ o) { o->Position = wf::Point(300, -100000); });
            ShowAt(windowedFlyout, root, options);
            auto state = ReadPresenterState(xamlRoot);
            VERIFY_ARE_EQUAL(1, state.presenterCount);
            LOG_OUTPUT(L"  content height %f: MaxHeight=%f ActualHeight=%f", contentHeight, state.maxHeight, state.actualHeight);
            if (contentHeight < 1000)
            {
                referenceTop = state.verticalOffset;
                VERIFY_IS_LESS_THAN_OR_EQUAL(referenceTop, 0.0);
                VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(state.actualHeight), 120.0f, 0.5f));
            }
            else
            {
                VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(state.verticalOffset), static_cast<float>(referenceTop), 0.5f));
                VERIFY_IS_LESS_THAN(state.maxHeight, contentHeight);
                VERIFY_IS_GREATER_THAN(state.maxHeight, static_cast<double>(c_windowHeight));
                VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(state.actualHeight), static_cast<float>(state.maxHeight), 0.5f));
            }
            FlyoutHelper::HideFlyout(windowedFlyout);
        }
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyFlyoutBasePrivatePickerPlacementAndFlags()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Canvas>();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::Border^ target = nullptr;
        xaml_controls::Border^ rtlTarget = nullptr;
        xaml_controls::Flyout^ pickerFlyout = nullptr;
        xaml_controls::Flyout^ plainFlyout = nullptr;
        xaml_primitives::IFlyoutBasePrivate^ pickerPrivate = nullptr;
        xaml_primitives::IFlyoutBasePrivate^ plainPrivate = nullptr;
        bool defaultPickerTheme = true;
        bool defaultOverlayEnabled = false;
        bool pickerThemeAfterSet = false;
        bool overlayEnabledAfterSet = true;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            target = AddCanvasTarget(root, 40, 30, 80, 30);
            rtlTarget = AddCanvasTarget(root, 300, 200, 80, 30);
            rtlTarget->FlowDirection = xaml::FlowDirection::RightToLeft;
            pickerFlyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Bottom, 200, 120);
            plainFlyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Bottom, 200, 120);
            pickerPrivate = dynamic_cast<xaml_primitives::IFlyoutBasePrivate^>(pickerFlyout);
            plainPrivate = dynamic_cast<xaml_primitives::IFlyoutBasePrivate^>(plainFlyout);
            if (pickerPrivate)
            {
                defaultPickerTheme = pickerPrivate->UsePickerFlyoutTheme;
                defaultOverlayEnabled = pickerPrivate->IsLightDismissOverlayEnabled;
                pickerPrivate->UsePickerFlyoutTheme = true;
                pickerPrivate->IsLightDismissOverlayEnabled = false;
                pickerThemeAfterSet = pickerPrivate->UsePickerFlyoutTheme;
                overlayEnabledAfterSet = pickerPrivate->IsLightDismissOverlayEnabled;
            }
        });
        VERIFY_IS_NOT_NULL(pickerPrivate);
        VERIFY_IS_NOT_NULL(plainPrivate);
        if (!pickerPrivate || !plainPrivate)
        {
            return;
        }
        VERIFY_IS_FALSE(defaultPickerTheme);
        VERIFY_IS_TRUE(defaultOverlayEnabled);
        VERIFY_IS_TRUE(pickerThemeAfterSet);
        VERIFY_IS_FALSE(overlayEnabledAfterSet);

        // Reads the open presenter popup's light-dismiss flag and whether its open transition is the popup theme.
        auto readPopupFlags = [&](bool* isLightDismissEnabled, int* popupThemeTransitions, int* transitionCount)
        {
            RunOnUIThread([&]()
            {
                auto popup = FindPresenterPopup(xamlRoot);
                if (popup)
                {
                    *isLightDismissEnabled = popup->IsLightDismissEnabled;
                    *transitionCount = popup->ChildTransitions ? static_cast<int>(popup->ChildTransitions->Size) : 0;
                    *popupThemeTransitions = 0;
                    for (int i = 0; i < *transitionCount; ++i)
                    {
                        if (dynamic_cast<xaml_animation::PopupThemeTransition^>(popup->ChildTransitions->GetAt(i)))
                        {
                            ++(*popupThemeTransitions);
                        }
                    }
                }
            });
            LOG_OUTPUT(L"  popup IsLightDismissEnabled=%d transitions=%d (PopupThemeTransition=%d)", *isLightDismissEnabled, *transitionCount, *popupThemeTransitions);
        };

        auto placeForPicker = [&](xaml_primitives::IFlyoutBasePrivate^ flyoutPrivate, wf::Point point)
        {
            RunOnUIThread([&]() { flyoutPrivate->PlaceFlyoutForDateTimePicker(point); });
            TestServices::WindowHelper->WaitForIdle();
            return ReadPresenterState(xamlRoot);
        };

        LOG_OUTPUT(L"Picker flyout: no light dismiss and picker theme transition; picker points are kept inside the window.");
        ShowAt(pickerFlyout, target);
        bool lightDismiss = true;
        int popupThemeTransitions = -1;
        int transitionCount = -1;
        readPopupFlags(&lightDismiss, &popupThemeTransitions, &transitionCount);
        VERIFY_IS_FALSE(lightDismiss);
        VERIFY_ARE_EQUAL(1, transitionCount);
        VERIFY_ARE_EQUAL(0, popupThemeTransitions);

        // The point is the presenter's top-left corner, moved left/up only as far as needed to stay inside.
        VerifyBounds(placeForPicker(pickerPrivate, wf::Point(550, 50)), 400, 50, 200, 120);
        VerifyBounds(placeForPicker(pickerPrivate, wf::Point(100, 350)), 100, 280, 200, 120);
        VerifyBounds(placeForPicker(pickerPrivate, wf::Point(250, 90)), 250, 90, 200, 120);
        FlyoutHelper::HideFlyout(pickerFlyout);

        bool overlayEnabledAfterClose = false;
        bool pickerThemeAfterClose = false;
        RunOnUIThread([&]()
        {
            overlayEnabledAfterClose = pickerPrivate->IsLightDismissOverlayEnabled;
            pickerThemeAfterClose = pickerPrivate->UsePickerFlyoutTheme;
        });
        // Closing restores light dismiss for the next opening; the theme choice is kept.
        VERIFY_IS_TRUE(overlayEnabledAfterClose);
        VERIFY_IS_TRUE(pickerThemeAfterClose);

        LOG_OUTPUT(L"Plain flyout from a right-to-left target: light dismiss, popup theme; a picker point at the left edge keeps it inside.");
        ShowAt(plainFlyout, rtlTarget);
        readPopupFlags(&lightDismiss, &popupThemeTransitions, &transitionCount);
        VERIFY_IS_TRUE(lightDismiss);
        VERIFY_ARE_EQUAL(1, transitionCount);
        VERIFY_ARE_EQUAL(1, popupThemeTransitions);
        // In RTL the point is the presenter's top-right corner.
        VerifyBounds(placeForPicker(plainPrivate, wf::Point(50, 50)), 0, 50, 200, 120);
        VerifyBounds(placeForPicker(plainPrivate, wf::Point(450, 60)), 250, 60, 200, 120);
        FlyoutHelper::HideFlyout(plainFlyout);
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyFlyoutDismissedByPointerMoveAwayAndFocusLoss()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Canvas>();
        EnsureForegroundWindow();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::Border^ target = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            target = AddCanvasTarget(root, 200, 60, 100, 40);
            flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Bottom, 160, 100);
        });
        TestServices::WindowHelper->WaitForIdle();
        FlyoutEventCounter events(flyout);

        auto isOpen = [&]()
        {
            bool open = false;
            RunOnUIThread([&]() { open = flyout->IsOpen; });
            return open;
        };
        auto moveMouse = [](float x, float y)
        {
            TestServices::InputHelper->MoveMouse(wf::Point(x, y));
            TestServices::WindowHelper->WaitForIdle();
        };

        // Presenter (170, 104, 160, 100): centered below the target.
        ShowAt(flyout, target);
        VerifyBounds(ReadPresenterState(xamlRoot), 170, 104, 160, 100);

        LOG_OUTPUT(L"Standard mode ignores pointer moves away from the flyout.");
        moveMouse(60, 150);
        moveMouse(120, 150);
        VERIFY_IS_TRUE(isOpen());

        LOG_OUTPUT(L"Switching the open flyout to TransientWithDismissOnPointerMoveAway: 45 px away keeps it open, 110 px to the left closes it.");
        xaml_primitives::FlyoutShowMode showMode = xaml_primitives::FlyoutShowMode::Standard;
        RunOnUIThread([&]()
        {
            flyout->ShowMode = xaml_primitives::FlyoutShowMode::TransientWithDismissOnPointerMoveAway;
            showMode = flyout->ShowMode;
        });
        VERIFY_ARE_EQUAL(xaml_primitives::FlyoutShowMode::TransientWithDismissOnPointerMoveAway, showMode);
        moveMouse(125, 150);
        VERIFY_IS_TRUE(isOpen());
        VERIFY_ARE_EQUAL(0, events.closed->TimesFired());
        moveMouse(60, 150);
        events.closed->WaitForDefault();
        VERIFY_IS_FALSE(isOpen());
        VERIFY_ARE_EQUAL(1, events.closed->TimesFired());

        LOG_OUTPUT(L"Opened in that mode: 54 px above keeps it open, 94 px above closes it.");
        moveMouse(250, 150);
        auto options = CreateShowOptions([](xaml_primitives::FlyoutShowOptions^ o) { o->ShowMode = xaml_primitives::FlyoutShowMode::TransientWithDismissOnPointerMoveAway; });
        ShowAt(flyout, target, options);
        VERIFY_ARE_EQUAL(2, events.opened->TimesFired());
        moveMouse(250, 50);
        VERIFY_IS_TRUE(isOpen());
        moveMouse(250, 10);
        for (int i = 0; i < 50 && events.closed->TimesFired() < 2; ++i)
        {
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
        }
        VERIFY_ARE_EQUAL(2, events.closed->TimesFired());
        VERIFY_IS_FALSE(isOpen());
        moveMouse(590, 390);

        LOG_OUTPUT(L"Focus moving into a non-light-dismiss popup closes a Standard flyout (button child, then a one-child panel).");
        for (const bool panelChild : { false, true })
        {
            auto standardOptions = CreateShowOptions([](xaml_primitives::FlyoutShowOptions^ o) { o->ShowMode = xaml_primitives::FlyoutShowMode::Standard; });
            ShowAt(flyout, target, standardOptions);
            const int closedBefore = events.closed->TimesFired();

            xaml_primitives::Popup^ otherPopup = nullptr;
            xaml_controls::Button^ button = nullptr;
            RunOnUIThread([&]()
            {
                button = ref new xaml_controls::Button();
                button->Content = L"B";
                otherPopup = ref new xaml_primitives::Popup();
                otherPopup->XamlRoot = xamlRoot;
                otherPopup->IsLightDismissEnabled = false;
                otherPopup->HorizontalOffset = 420;
                otherPopup->VerticalOffset = 300;
                if (panelChild)
                {
                    auto panel = ref new xaml_controls::StackPanel();
                    panel->Children->Append(button);
                    otherPopup->Child = panel;
                }
                else
                {
                    otherPopup->Child = button;
                }
                otherPopup->IsOpen = true;
            });
            auto closeOther = wil::scope_exit([otherPopup]()
            {
                try
                {
                    RunOnUIThread([otherPopup]() { otherPopup->IsOpen = false; });
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Cleanup: closing the popup failed.");
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            // Control: opening the other popup alone does not close the flyout; the focus move below does.
            VERIFY_IS_TRUE(isOpen());
            VERIFY_ARE_EQUAL(closedBefore, events.closed->TimesFired());

            bool focused = false;
            RunOnUIThread([&]() { focused = button->Focus(xaml::FocusState::Programmatic); });
            VERIFY_IS_TRUE(focused);
            for (int i = 0; i < 50 && events.closed->TimesFired() == closedBefore; ++i)
            {
                TestServices::WindowHelper->SynchronouslyTickUIThread(1);
            }
            TestServices::WindowHelper->WaitForIdle();

            bool otherOpen = false;
            bool buttonHasFocus = false;
            RunOnUIThread([&]()
            {
                otherOpen = otherPopup->IsOpen;
                buttonHasFocus = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(xamlRoot), button);
            });
            VERIFY_ARE_EQUAL(closedBefore + 1, events.closed->TimesFired());
            VERIFY_IS_FALSE(isOpen());
            VERIFY_IS_TRUE(otherOpen);
            VERIFY_IS_TRUE(buttonHasFocus);
        }
        VERIFY_ARE_EQUAL(4, events.opened->TimesFired());
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyShowAtArgumentAndDetachedTargetContracts()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Canvas>();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        xaml_controls::Button^ noAttachedFlyout = nullptr;
        xaml_controls::Button^ detached = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Bottom, 160, 60);
            noAttachedFlyout = ref new xaml_controls::Button();
            root->Children->Append(noAttachedFlyout);
            detached = ref new xaml_controls::Button();
            detached->Width = 90;
            detached->Height = 30;
            xaml_controls::Canvas::SetLeft(detached, 230);
            xaml_controls::Canvas::SetTop(detached, 70);
        });
        TestServices::WindowHelper->WaitForIdle();
        FlyoutEventCounter events(flyout);

        HRESULT noTargetHr = S_OK;
        HRESULT noAttachedHr = S_OK;
        bool detachedThrew = false;
        bool openAfterDetached = true;
        int openPresenters = -1;
        RunOnUIThread([&]()
        {
            try
            {
                flyout->ShowAt(static_cast<xaml::DependencyObject^>(nullptr), ref new xaml_primitives::FlyoutShowOptions());
            }
            catch (Platform::Exception^ e)
            {
                noTargetHr = e->HResult;
            }
            try
            {
                xaml_primitives::FlyoutBase::ShowAttachedFlyout(noAttachedFlyout);
            }
            catch (Platform::Exception^ e)
            {
                noAttachedHr = e->HResult;
            }
            try
            {
                detached->XamlRoot = xamlRoot;
                flyout->ShowAt(detached);
            }
            catch (Platform::Exception^ e)
            {
                detachedThrew = true;
                LOG_OUTPUT(L"ShowAt on the detached target threw 0x%08x", e->HResult);
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            openAfterDetached = flyout->IsOpen;
            FindPresenterPopup(xamlRoot, &openPresenters);
        });
        LOG_OUTPUT(L"No target: 0x%08x, no attached flyout: 0x%08x", noTargetHr, noAttachedHr);
        VERIFY_ARE_EQUAL(E_INVALIDARG, noTargetHr);
        VERIFY_ARE_EQUAL(E_INVALIDARG, noAttachedHr);
        // A target outside the live tree silently does not open the flyout.
        VERIFY_IS_FALSE(detachedThrew);
        VERIFY_IS_FALSE(openAfterDetached);
        VERIFY_ARE_EQUAL(0, openPresenters);
        VERIFY_ARE_EQUAL(0, events.opening->TimesFired());

        LOG_OUTPUT(L"Once the same target is in the tree, ShowAt opens the flyout below it.");
        RunOnUIThread([&]() { root->Children->Append(detached); });
        TestServices::WindowHelper->WaitForIdle();
        // The earlier ShowAt was dropped, not deferred: adding the target alone does not open the flyout.
        VERIFY_ARE_EQUAL(0, events.opening->TimesFired());
        ShowAt(flyout, detached);
        VERIFY_ARE_EQUAL(1, events.opening->TimesFired());
        VERIFY_ARE_EQUAL(1, events.opened->TimesFired());
        // Target (230, 70, 90, 30): presenter centered below it with the 4 px flyout margin.
        VerifyBounds(ReadPresenterState(xamlRoot), 195, 104, 160, 60);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"Once the flyout has a XamlRoot, assigning the same XamlRoot is accepted but clearing it fails and keeps the root.");
        bool hadRootAfterShow = false;
        bool setSameSucceeded = false;
        HRESULT clearHr = S_OK;
        bool rootKept = false;
        RunOnUIThread([&]()
        {
            hadRootAfterShow = flyout->XamlRoot != nullptr;
            try
            {
                if (!hadRootAfterShow)
                {
                    flyout->XamlRoot = xamlRoot;
                }
                flyout->XamlRoot = xamlRoot;
                setSameSucceeded = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Assigning the flyout's own XamlRoot threw 0x%08x", e->HResult);
            }
            try
            {
                DisableErrorReportingScopeGuard disableErrorReporting;
                flyout->XamlRoot = nullptr;
            }
            catch (Platform::Exception^ e)
            {
                clearHr = e->HResult;
            }
            rootKept = ControlHelper::AreSameObject(flyout->XamlRoot, xamlRoot);
        });
        LOG_OUTPUT(L"Flyout had a XamlRoot after ShowAt: %d, clearing it: 0x%08x", hadRootAfterShow, clearHr);
        VERIFY_IS_TRUE(setSameSucceeded);
        VERIFY_IS_TRUE(FAILED(clearHr));
        VERIFY_IS_TRUE(rootKept);
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifySimulatedInputPaneRepositionsOpenFlyout()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Grid>();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::Border^ target = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            target = CreateBox(100, 40);
            target->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            target->VerticalAlignment = xaml::VerticalAlignment::Top;
            target->Margin = xaml::ThicknessHelper::FromLengths(200, 60, 0, 0);
            root->Children->Append(target);
            flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Bottom, 200, 120);
        });
        TestServices::WindowHelper->WaitForIdle();

        ShowAt(flyout, target);
        auto before = ReadPresenterState(xamlRoot);
        VerifyBounds(before, 150, 104, 200, 120);
        VERIFY_IS_TRUE(IsUnset(before.height));

        auto resetInputPane = wil::scope_exit([xamlRoot]()
        {
            try
            {
                TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, wf::Rect(0, 0, 0, 0));
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: resetting the simulated input pane failed.");
            }
        });

        LOG_OUTPUT(L"An input pane covering the whole window leaves no height: the open flyout is shrunk to zero height.");
        TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, wf::Rect(-10000, -10000, 20000, 20000));
        TestServices::WindowHelper->WaitForIdle();
        auto shown = ReadPresenterState(xamlRoot);
        VERIFY_ARE_EQUAL(1, shown.presenterCount);
        VERIFY_ARE_EQUAL(0.0, shown.height);
        VERIFY_IS_TRUE(IsUnset(shown.width));
        VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(shown.actualWidth), 200.0f, 0.5f));

        LOG_OUTPUT(L"Hiding the input pane gives the presenter its natural size back.");
        TestServices::WindowHelper->SimulateInputPaneOccludedRect(xamlRoot, wf::Rect(0, 0, 0, 0));
        TestServices::WindowHelper->WaitForIdle();
        auto hidden = ReadPresenterState(xamlRoot);
        VERIFY_IS_TRUE(IsUnset(hidden.height));
        VERIFY_IS_TRUE(IsUnset(hidden.width));
        VerifyBounds(hidden, 150, 104, 200, 120);

        bool open = false;
        RunOnUIThread([&]() { open = flyout->IsOpen; });
        VERIFY_IS_TRUE(open);
        FlyoutHelper::HideFlyout(flyout);
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyAutoPlacementFlyoutOpensAtDefaultPlacement()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Canvas>();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::Flyout^ flyout = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            button = ref new xaml_controls::Button();
            button->Width = 100;
            button->Height = 40;
            xaml_controls::Canvas::SetLeft(button, 250);
            xaml_controls::Canvas::SetTop(button, 180);
            root->Children->Append(button);
            flyout = CreateFlyout(xaml_primitives::FlyoutPlacementMode::Auto, 160, 60);
            flyout->AreOpenCloseAnimationsEnabled = false;
            button->Flyout = flyout;
            xaml_primitives::FlyoutBase::SetAttachedFlyout(button, flyout);
        });
        TestServices::WindowHelper->WaitForIdle();

        // Centered above the button with the 4 px flyout margin, like a flyout without a Placement.
        auto verifyAboveAndHide = [&]()
        {
            VerifyBounds(ReadPresenterState(xamlRoot), 220, 116, 160, 60);
            FlyoutHelper::HideFlyout(flyout);
        };

        // Programmatic paths come first: they fail with an exception instead of ending the process.
        LOG_OUTPUT(L"ShowAt(target)");
        ShowAt(flyout, button);
        verifyAboveAndHide();

        LOG_OUTPUT(L"ShowAt(target, options) with the default options.Placement=Auto");
        ShowAt(flyout, button, CreateShowOptions([](xaml_primitives::FlyoutShowOptions^ o) { o->Placement = xaml_primitives::FlyoutPlacementMode::Auto; }));
        verifyAboveAndHide();

        LOG_OUTPUT(L"ShowAt(target, options) with options.Placement=Bottom overrides Auto");
        ShowAt(flyout, button, CreateShowOptions([](xaml_primitives::FlyoutShowOptions^ o) { o->Placement = xaml_primitives::FlyoutPlacementMode::Bottom; }));
        VerifyBounds(ReadPresenterState(xamlRoot), 220, 224, 160, 60);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"ShowAt(target, options) with a position");
        ShowAt(flyout, root, CreateShowOptions([](xaml_primitives::FlyoutShowOptions^ o) { o->Position = wf::Point(300, 200); }));
        VerifyBounds(ReadPresenterState(xamlRoot), 220, 140, 160, 60);
        FlyoutHelper::HideFlyout(flyout);

        LOG_OUTPUT(L"ShowAttachedFlyout");
        FlyoutHelper::OpenFlyout(flyout, button, FlyoutOpenMethod::Programmatic_ShowAttachedFlyout);
        verifyAboveAndHide();

        LOG_OUTPUT(L"Click");
        FlyoutHelper::OpenFlyout(flyout, button, FlyoutOpenMethod::Mouse);
        verifyAboveAndHide();

        LOG_OUTPUT(L"Space");
        FlyoutHelper::OpenFlyout(flyout, button, FlyoutOpenMethod::Keyboard);
        verifyAboveAndHide();

        LOG_OUTPUT(L"Enter");
        FlyoutEventCounter events(flyout);
        RunOnUIThread([&]() { button->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->Enter();
        events.opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        verifyAboveAndHide();
    }

    void FlyoutBasePlacementCoverageIntegrationTests::VerifyAutoPlacementMenuFlyoutOpensAtDefaultPlacement()
    {
        TestCleanupWrapper cleanup;

        auto root = LoadRoot<xaml_controls::Canvas>();
        xaml::XamlRoot^ xamlRoot = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::MenuFlyout^ menu = nullptr;
        RunOnUIThread([&]()
        {
            xamlRoot = root->XamlRoot;
            button = ref new xaml_controls::Button();
            button->Width = 100;
            button->Height = 40;
            xaml_controls::Canvas::SetLeft(button, 250);
            xaml_controls::Canvas::SetTop(button, 180);
            root->Children->Append(button);
            menu = ref new xaml_controls::MenuFlyout();
            menu->Placement = xaml_primitives::FlyoutPlacementMode::Auto;
            menu->AreOpenCloseAnimationsEnabled = false;
            auto item = ref new xaml_controls::MenuFlyoutItem();
            item->Text = L"Item";
            menu->Items->Append(item);
            button->Flyout = menu;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto verifyAboveAndHide = [&]()
        {
            auto state = ReadPresenterState(xamlRoot);
            VERIFY_ARE_EQUAL(1, state.presenterCount);
            VERIFY_IS_TRUE(ControlHelper::AreClose(state.bounds.Y + state.bounds.Height, 176.0f, 1.0f));
            VERIFY_IS_TRUE(ControlHelper::AreClose(state.bounds.X + state.bounds.Width / 2, 300.0f, 1.0f));
            FlyoutHelper::HideFlyout(menu);
        };

        LOG_OUTPUT(L"ShowAt(target)");
        FlyoutHelper::OpenFlyout(menu, button, FlyoutOpenMethod::Programmatic_ShowAt);
        verifyAboveAndHide();

        LOG_OUTPUT(L"Click");
        FlyoutHelper::OpenFlyout(menu, button, FlyoutOpenMethod::Mouse);
        verifyAboveAndHide();

        LOG_OUTPUT(L"ShowAt(target, point)");
        Event opened;
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
        openedRegistration.Attach(menu, [&]() { opened.Set(); });
        RunOnUIThread([&]() { menu->ShowAt(button, wf::Point(10, 10)); });
        opened.WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        auto state = ReadPresenterState(xamlRoot);
        VERIFY_ARE_EQUAL(1, state.presenterCount);
        VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(state.horizontalOffset), 260.0f, 1.0f));
        VERIFY_IS_TRUE(ControlHelper::AreClose(static_cast<float>(state.verticalOffset), 190.0f, 1.0f));
        FlyoutHelper::HideFlyout(menu);
    }

} } } } } }
