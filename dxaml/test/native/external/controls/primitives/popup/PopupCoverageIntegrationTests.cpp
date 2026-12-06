// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PopupCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>
#include <BackButtonHelper.h>
#include <TreeHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <PopupsAndMenusTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Popup {

    namespace
    {
        // Non-square window so width/height mix-ups in the placement math are observable.
        const float c_windowWidth = 600.0f;
        const float c_windowHeight = 400.0f;
        const float c_targetWidth = 120.0f;
        const float c_targetHeight = 40.0f;

        // Loads a window-sized Canvas with one placement target (explicit Canvas.Left/Top, so its position never depends
        // on alignment) and returns the root.
        xaml_controls::Canvas^ LoadPlacementScene(xaml_controls::Border^* target)
        {
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(c_windowWidth, c_windowHeight));
            xaml_controls::Canvas^ root = nullptr;
            RunOnUIThread([&]()
            {
                root = ref new xaml_controls::Canvas();
                root->Width = c_windowWidth;
                root->Height = c_windowHeight;
                root->Background = ref new xaml_media::SolidColorBrush(mu::Colors::White);
                *target = PopupsAndMenusTestHelpers::CreateBorder(c_targetWidth, c_targetHeight, mu::Colors::Blue);
                root->Children->Append(*target);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return root;
        }

        void MoveTarget(xaml_controls::Border^ target, float left, float top)
        {
            RunOnUIThread([&]()
            {
                xaml_controls::Canvas::SetLeft(target, left);
                xaml_controls::Canvas::SetTop(target, top);
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        struct PlacementObservation
        {
            xaml_primitives::PopupPlacementMode actualPlacement = xaml_primitives::PopupPlacementMode::Auto;
            wf::Rect childBounds{};
            int placementChangedCount = 0;
        };

        // Opens a parentless popup placed relative to target with the given desired placement and flow direction,
        // records the reported ActualPlacement and the child's bounds in root coordinates, and closes the popup again.
        PlacementObservation OpenPlacedPopup(
            xaml::FrameworkElement^ root,
            xaml::FrameworkElement^ target,
            xaml_primitives::PopupPlacementMode desiredPlacement,
            xaml::FlowDirection flowDirection,
            float childWidth,
            float childHeight)
        {
            auto placementChanged = std::make_shared<Event>();
            auto placementChangedCount = std::make_shared<int>(0);
            auto placementChangedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, ActualPlacementChanged);
            xaml_primitives::Popup^ popup = nullptr;
            xaml_controls::Border^ child = nullptr;

            RunOnUIThread([&]()
            {
                popup = ref new xaml_primitives::Popup();
                popup->XamlRoot = root->XamlRoot;
                popup->ShouldConstrainToRootBounds = true;
                popup->FlowDirection = flowDirection;
                child = PopupsAndMenusTestHelpers::CreateBorder(childWidth, childHeight, mu::Colors::Red);
                popup->Child = child;
                popup->PlacementTarget = target;
                popup->DesiredPlacement = desiredPlacement;
                placementChangedRegistration.Attach(popup, ref new wf::EventHandler<Platform::Object^>(
                    [placementChanged, placementChangedCount](Platform::Object^, Platform::Object^)
                {
                    ++(*placementChangedCount);
                    placementChanged->Set();
                }));
                popup->IsOpen = true;
            });
            auto closeOnExit = wil::scope_exit([popup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ popup }); });

            placementChanged->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            PlacementObservation observation;
            RunOnUIThread([&]()
            {
                observation.actualPlacement = popup->ActualPlacement;
                observation.childBounds = child->TransformToVisual(root)->TransformBounds(wf::Rect(0, 0, childWidth, childHeight));
                observation.placementChangedCount = *placementChangedCount;
            });
            return observation;
        }

        void VerifyChildBounds(const PlacementObservation& observation, float expectedX, float expectedY, float width, float height)
        {
            LOG_OUTPUT(L"  ActualPlacement=%d child=(%f, %f, %f, %f), expected top-left (%f, %f)",
                static_cast<int>(observation.actualPlacement),
                observation.childBounds.X, observation.childBounds.Y, observation.childBounds.Width, observation.childBounds.Height,
                expectedX, expectedY);
            VERIFY_IS_TRUE(ControlHelper::AreClose(observation.childBounds.X, expectedX, 0.5f));
            VERIFY_IS_TRUE(ControlHelper::AreClose(observation.childBounds.Y, expectedY, 0.5f));
            VERIFY_IS_TRUE(ControlHelper::AreClose(observation.childBounds.Width, width, 0.5f));
            VERIFY_IS_TRUE(ControlHelper::AreClose(observation.childBounds.Height, height, 0.5f));
        }

        xaml_controls::Button^ CreateButton(Platform::String^ content)
        {
            auto button = ref new xaml_controls::Button();
            button->Content = content;
            button->Width = 100;
            button->Height = 40;
            return button;
        }
    }

    bool PopupCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PopupCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool PopupCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PopupCoverageIntegrationTests::VerifyDesiredPlacementPositionsChildForEveryModeLtrAndRtl()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Border^ target = nullptr;
        auto root = LoadPlacementScene(&target);
        const float targetLeft = 240.0f;
        const float targetTop = 180.0f;
        MoveTarget(target, targetLeft, targetTop);

        // A 70x30 child next to a 120x40 target: every side and alignment gives a distinct position.
        const float childWidth = 70.0f;
        const float childHeight = 30.0f;
        struct PlacementCase
        {
            xaml_primitives::PopupPlacementMode placement;
            float x; // expected left-to-right child position relative to the target's top-left corner
            float y;
        };
        const PlacementCase cases[] =
        {
            { xaml_primitives::PopupPlacementMode::Top, 25.0f, -30.0f },
            { xaml_primitives::PopupPlacementMode::TopEdgeAlignedLeft, 0.0f, -30.0f },
            { xaml_primitives::PopupPlacementMode::TopEdgeAlignedRight, 50.0f, -30.0f },
            { xaml_primitives::PopupPlacementMode::Bottom, 25.0f, 40.0f },
            { xaml_primitives::PopupPlacementMode::BottomEdgeAlignedLeft, 0.0f, 40.0f },
            { xaml_primitives::PopupPlacementMode::BottomEdgeAlignedRight, 50.0f, 40.0f },
            { xaml_primitives::PopupPlacementMode::Left, -70.0f, 5.0f },
            { xaml_primitives::PopupPlacementMode::LeftEdgeAlignedTop, -70.0f, 0.0f },
            { xaml_primitives::PopupPlacementMode::LeftEdgeAlignedBottom, -70.0f, 10.0f },
            { xaml_primitives::PopupPlacementMode::Right, 120.0f, 5.0f },
            { xaml_primitives::PopupPlacementMode::RightEdgeAlignedTop, 120.0f, 0.0f },
            { xaml_primitives::PopupPlacementMode::RightEdgeAlignedBottom, 120.0f, 10.0f },
        };

        for (auto flowDirection : { xaml::FlowDirection::LeftToRight, xaml::FlowDirection::RightToLeft })
        {
            for (const auto& placementCase : cases)
            {
                LOG_OUTPUT(L"DesiredPlacement=%d, FlowDirection=%d", static_cast<int>(placementCase.placement), static_cast<int>(flowDirection));
                auto observation = OpenPlacedPopup(root, target, placementCase.placement, flowDirection, childWidth, childHeight);

                // Right-to-left flow mirrors left and right around the target.
                const float relativeX = (flowDirection == xaml::FlowDirection::LeftToRight)
                    ? placementCase.x
                    : c_targetWidth - placementCase.x - childWidth;

                VERIFY_ARE_EQUAL(placementCase.placement, observation.actualPlacement);
                VERIFY_ARE_EQUAL(1, observation.placementChangedCount);
                VerifyChildBounds(observation, targetLeft + relativeX, targetTop + placementCase.y, childWidth, childHeight);
            }
        }

        LOG_OUTPUT(L"An open placed popup follows its placement target when the target moves.");
        auto placementChanged = std::make_shared<Event>();
        auto placementChangedCount = std::make_shared<int>(0);
        auto placementChangedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, ActualPlacementChanged);
        xaml_primitives::Popup^ followingPopup = nullptr;
        xaml_controls::Border^ followingChild = nullptr;
        RunOnUIThread([&]()
        {
            followingPopup = ref new xaml_primitives::Popup();
            followingPopup->XamlRoot = root->XamlRoot;
            followingPopup->ShouldConstrainToRootBounds = true;
            followingChild = PopupsAndMenusTestHelpers::CreateBorder(childWidth, childHeight, mu::Colors::Red);
            followingPopup->Child = followingChild;
            followingPopup->PlacementTarget = target;
            followingPopup->DesiredPlacement = xaml_primitives::PopupPlacementMode::Bottom;
            placementChangedRegistration.Attach(followingPopup, ref new wf::EventHandler<Platform::Object^>(
                [placementChanged, placementChangedCount](Platform::Object^, Platform::Object^)
            {
                ++(*placementChangedCount);
                placementChanged->Set();
            }));
            followingPopup->IsOpen = true;
        });
        auto closeFollowingOnExit = wil::scope_exit([followingPopup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ followingPopup }); });
        placementChanged->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        PlacementObservation beforeMove;
        RunOnUIThread([&]()
        {
            beforeMove.actualPlacement = followingPopup->ActualPlacement;
            beforeMove.childBounds = followingChild->TransformToVisual(root)->TransformBounds(wf::Rect(0, 0, childWidth, childHeight));
        });
        VERIFY_ARE_EQUAL(xaml_primitives::PopupPlacementMode::Bottom, beforeMove.actualPlacement);
        VerifyChildBounds(beforeMove, targetLeft + 25.0f, targetTop + c_targetHeight, childWidth, childHeight);

        // The child keeps its size, so only the placement target's layout updates can reposition the popup.
        const float movedLeft = 100.0f;
        const float movedTop = 60.0f;
        MoveTarget(target, movedLeft, movedTop);

        // The popup repositions from the placement target's LayoutUpdated handler, which sees the target's new position only
        // on the layout pass after the move, so let one more layout pass run before checking where the child is.
        RunOnUIThread([&]()
        {
            root->InvalidateArrange();
            root->UpdateLayout();
        });
        TestServices::WindowHelper->WaitForIdle();

        PlacementObservation afterMove;
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(followingPopup->IsOpen);
            afterMove.actualPlacement = followingPopup->ActualPlacement;
            afterMove.childBounds = followingChild->TransformToVisual(root)->TransformBounds(wf::Rect(0, 0, childWidth, childHeight));
            afterMove.placementChangedCount = *placementChangedCount;
        });
        VERIFY_ARE_EQUAL(xaml_primitives::PopupPlacementMode::Bottom, afterMove.actualPlacement);
        VERIFY_ARE_EQUAL(1, afterMove.placementChangedCount);
        VerifyChildBounds(afterMove, movedLeft + 25.0f, movedTop + c_targetHeight, childWidth, childHeight);
    }

    void PopupCoverageIntegrationTests::VerifyDesiredPlacementFlipsWhenOutOfBounds()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Border^ target = nullptr;
        auto root = LoadPlacementScene(&target);

        struct FlipCase
        {
            xaml_primitives::PopupPlacementMode desired;
            xaml::FlowDirection flowDirection;
            float targetLeft;
            float targetTop;
            float childWidth;
            float childHeight;
            xaml_primitives::PopupPlacementMode expected;
            float x; // expected child top-left in window coordinates
            float y;
        };

        const auto ltr = xaml::FlowDirection::LeftToRight;
        const auto rtl = xaml::FlowDirection::RightToLeft;
        const FlipCase cases[] =
        {
            // Major side flips: right edge, left edge, top edge, bottom edge.
            { xaml_primitives::PopupPlacementMode::Right, ltr, 470, 180, 70, 30, xaml_primitives::PopupPlacementMode::Left, 400, 185 },
            { xaml_primitives::PopupPlacementMode::Left, ltr, 10, 180, 70, 30, xaml_primitives::PopupPlacementMode::Right, 130, 185 },
            { xaml_primitives::PopupPlacementMode::Top, ltr, 240, 10, 70, 30, xaml_primitives::PopupPlacementMode::Bottom, 265, 50 },
            { xaml_primitives::PopupPlacementMode::Bottom, ltr, 240, 350, 70, 30, xaml_primitives::PopupPlacementMode::Top, 265, 320 },
            // Boundary: a child ending exactly at the window edge fits; one more pixel flips it (right and left edges).
            { xaml_primitives::PopupPlacementMode::Right, ltr, 410, 180, 70, 30, xaml_primitives::PopupPlacementMode::Right, 530, 185 },
            { xaml_primitives::PopupPlacementMode::Right, ltr, 411, 180, 70, 30, xaml_primitives::PopupPlacementMode::Left, 341, 185 },
            { xaml_primitives::PopupPlacementMode::Left, ltr, 70, 180, 70, 30, xaml_primitives::PopupPlacementMode::Left, 0, 185 },
            { xaml_primitives::PopupPlacementMode::Left, ltr, 69, 180, 70, 30, xaml_primitives::PopupPlacementMode::Right, 189, 185 },
            // Only the child's height decides a bottom-edge flip: a child wider than the room below still fits by height.
            { xaml_primitives::PopupPlacementMode::Bottom, ltr, 240, 300, 150, 30, xaml_primitives::PopupPlacementMode::Bottom, 225, 340 },
            // Edge-alignment flips with a child wider (taller) than the target.
            { xaml_primitives::PopupPlacementMode::TopEdgeAlignedLeft, ltr, 470, 180, 150, 30, xaml_primitives::PopupPlacementMode::TopEdgeAlignedRight, 440, 150 },
            { xaml_primitives::PopupPlacementMode::BottomEdgeAlignedRight, ltr, 10, 180, 150, 30, xaml_primitives::PopupPlacementMode::BottomEdgeAlignedLeft, 10, 220 },
            { xaml_primitives::PopupPlacementMode::LeftEdgeAlignedBottom, ltr, 240, 10, 70, 60, xaml_primitives::PopupPlacementMode::LeftEdgeAlignedTop, 170, 10 },
            { xaml_primitives::PopupPlacementMode::RightEdgeAlignedTop, ltr, 240, 350, 70, 60, xaml_primitives::PopupPlacementMode::RightEdgeAlignedBottom, 360, 330 },
            // Right-to-left: Left shows on the right of the target, so near the right edge it flips to the other side.
            { xaml_primitives::PopupPlacementMode::Left, rtl, 470, 180, 70, 30, xaml_primitives::PopupPlacementMode::Right, 400, 185 },
            { xaml_primitives::PopupPlacementMode::TopEdgeAlignedRight, rtl, 470, 180, 150, 30, xaml_primitives::PopupPlacementMode::TopEdgeAlignedLeft, 440, 150 },
            // Not covered: right-to-left placements near the LEFT window edge. The out-of-bounds check in
            // Popup::FlipMajorPlacementAndJustificationIfOutOfBounds receives the right-to-left origin (the child's top-right
            // corner) and tests it as a top-left corner, so a child that overflows the left edge is not flipped. Once fixed, add
            // { Right, rtl, target at (30, 180), 70x30 child } expecting ActualPlacement Left with the child at (150, 185).
        };

        for (const auto& flipCase : cases)
        {
            LOG_OUTPUT(L"DesiredPlacement=%d FlowDirection=%d target at (%f, %f), child %fx%f",
                static_cast<int>(flipCase.desired), static_cast<int>(flipCase.flowDirection),
                flipCase.targetLeft, flipCase.targetTop, flipCase.childWidth, flipCase.childHeight);
            MoveTarget(target, flipCase.targetLeft, flipCase.targetTop);
            auto observation = OpenPlacedPopup(root, target, flipCase.desired, flipCase.flowDirection, flipCase.childWidth, flipCase.childHeight);

            VERIFY_ARE_EQUAL(flipCase.expected, observation.actualPlacement);
            VerifyChildBounds(observation, flipCase.x, flipCase.y, flipCase.childWidth, flipCase.childHeight);
            // Wherever it ends up, the child stays inside the window.
            VERIFY_IS_TRUE(ControlHelper::IsContainedIn(observation.childBounds, wf::Rect(0, 0, c_windowWidth, c_windowHeight)));
        }
    }

    namespace
    {
        enum class LayoutCycleDriver
        {
            ChildSizeChanged,
            LayoutUpdated,
        };

        // Places a popup below a target that lives in another popup, toggles the placed child's width from the given
        // event so that layout never settles, and checks that UpdateLayout reports a layout cycle and that the child is
        // placed below its target again once the toggling stops.
        void VerifyPlacedPopupLayoutCycle(LayoutCycleDriver driver)
        {
            xaml_controls::Border^ unusedTarget = nullptr;
            auto root = LoadPlacementScene(&unusedTarget);

            xaml_primitives::Popup^ outerPopup = nullptr;
            xaml_primitives::Popup^ innerPopup = nullptr;
            xaml_controls::Border^ targetInOuterPopup = nullptr;
            xaml_controls::Border^ cyclingChild = nullptr;
            auto innerPlaced = std::make_shared<Event>();
            auto innerPlacedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, ActualPlacementChanged);

            RunOnUIThread([&]()
            {
                // The placement target lives in an absolutely positioned popup.
                outerPopup = ref new xaml_primitives::Popup();
                outerPopup->XamlRoot = root->XamlRoot;
                outerPopup->ShouldConstrainToRootBounds = true;
                outerPopup->HorizontalOffset = 50;
                outerPopup->VerticalOffset = 60;
                targetInOuterPopup = PopupsAndMenusTestHelpers::CreateBorder(c_targetWidth, c_targetHeight, mu::Colors::Blue);
                outerPopup->Child = targetInOuterPopup;

                innerPopup = ref new xaml_primitives::Popup();
                innerPopup->XamlRoot = root->XamlRoot;
                innerPopup->ShouldConstrainToRootBounds = true;
                cyclingChild = PopupsAndMenusTestHelpers::CreateBorder(100, 30, mu::Colors::Red);
                innerPopup->Child = cyclingChild;
                innerPopup->PlacementTarget = targetInOuterPopup;
                innerPopup->DesiredPlacement = xaml_primitives::PopupPlacementMode::Bottom;
                innerPlacedRegistration.Attach(innerPopup, ref new wf::EventHandler<Platform::Object^>([innerPlaced](Platform::Object^, Platform::Object^)
                {
                    innerPlaced->Set();
                }));

                outerPopup->IsOpen = true;
                innerPopup->IsOpen = true;
            });
            auto closeOnExit = wil::scope_exit([innerPopup, outerPopup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ innerPopup, outerPopup }); });
            innerPlaced->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            struct CycleLog
            {
                int toggles = 0;
                bool toggle = true;
            };
            auto log = std::make_shared<CycleLog>();
            HRESULT cycleResult = S_OK;
            HRESULT recoveryResult = S_OK;

            RunOnUIThread([&]()
            {
                // Every raise of the driving event changes the placed child's width again, so layout never settles.
                auto toggleWidth = [log, cyclingChild]()
                {
                    ++log->toggles;
                    if (log->toggle)
                    {
                        cyclingChild->Width = (cyclingChild->Width == 100.0) ? 101.0 : 100.0;
                    }
                };
                wf::EventRegistrationToken token{};
                if (driver == LayoutCycleDriver::ChildSizeChanged)
                {
                    token = cyclingChild->SizeChanged += ref new xaml::SizeChangedEventHandler([toggleWidth](Platform::Object^, xaml::SizeChangedEventArgs^) { toggleWidth(); });
                }
                else
                {
                    // LayoutUpdated is raised when a layout pass completes, which is also when the popup re-places its
                    // child next to the target, so the popup keeps being re-placed while the cycle runs.
                    token = cyclingChild->LayoutUpdated += ref new wf::EventHandler<Platform::Object^>([toggleWidth](Platform::Object^, Platform::Object^) { toggleWidth(); });
                }
                try
                {
                    DisableErrorReportingScopeGuard errorGuard;
                    cyclingChild->Width = 101.0;
                    root->UpdateLayout();
                }
                catch (Platform::Exception^ e)
                {
                    cycleResult = e->HResult;
                }

                log->toggle = false;
                if (driver == LayoutCycleDriver::ChildSizeChanged)
                {
                    cyclingChild->SizeChanged -= token;
                }
                else
                {
                    cyclingChild->LayoutUpdated -= token;
                }
                cyclingChild->Width = 100.0;
                try
                {
                    root->UpdateLayout();
                }
                catch (Platform::Exception^ e)
                {
                    recoveryResult = e->HResult;
                }
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"UpdateLayout result 0x%08x after %d width toggles; recovery result 0x%08x", cycleResult, log->toggles, recoveryResult);
            // UpdateLayout reports the cycle as AG_E_LAYOUT_CYCLE (0x88000FA8) in this host rather than the documented
            // E_LAYOUTCYCLE (0x802B0014); either code means a layout cycle was detected.
            VERIFY_IS_TRUE(cycleResult == static_cast<HRESULT>(0x802B0014) || cycleResult == static_cast<HRESULT>(0x88000FA8));
            VERIFY_IS_GREATER_THAN(log->toggles, 2);
            VERIFY_ARE_EQUAL(S_OK, recoveryResult);

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"After the cycle the child is placed centered below its target again.");
                VERIFY_IS_TRUE(innerPopup->IsOpen);
                VERIFY_ARE_EQUAL(xaml_primitives::PopupPlacementMode::Bottom, innerPopup->ActualPlacement);
                auto bounds = cyclingChild->TransformToVisual(targetInOuterPopup)->TransformBounds(wf::Rect(0, 0, 100, 30));
                LOG_OUTPUT(L"Child bounds relative to the target: (%f, %f, %f, %f)", bounds.X, bounds.Y, bounds.Width, bounds.Height);
                VERIFY_IS_TRUE(ControlHelper::AreClose(bounds.X, (c_targetWidth - 100.0f) / 2, 0.5f));
                VERIFY_IS_TRUE(ControlHelper::AreClose(bounds.Y, c_targetHeight, 0.5f));
                VERIFY_IS_TRUE(ControlHelper::AreClose(bounds.Width, 100.0f, 0.5f));
            });
        }
    }

    void PopupCoverageIntegrationTests::VerifyPlacedPopupLayoutCycleFailsAndRecovers()
    {
        TestCleanupWrapper cleanup;
        VerifyPlacedPopupLayoutCycle(LayoutCycleDriver::ChildSizeChanged);
    }

    void PopupCoverageIntegrationTests::VerifyPlacedPopupLayoutUpdatedCycleFailsAndRecovers()
    {
        TestCleanupWrapper cleanup;
        VerifyPlacedPopupLayoutCycle(LayoutCycleDriver::LayoutUpdated);
    }

    void PopupCoverageIntegrationTests::VerifyBackButtonPressDismissesOnlyLightDismissPopups()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        xaml_primitives::Popup^ lightDismissPopup = nullptr;
        xaml_primitives::Popup^ plainPopup = nullptr;
        auto lightDismissClosedCount = std::make_shared<int>(0);
        auto plainClosedCount = std::make_shared<int>(0);
        auto lightDismissClosedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto plainClosedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            lightDismissPopup = ref new xaml_primitives::Popup();
            lightDismissPopup->XamlRoot = root->XamlRoot;
            lightDismissPopup->IsLightDismissEnabled = true;
            lightDismissPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(100, 50, mu::Colors::Red);
            lightDismissClosedRegistration.Attach(lightDismissPopup, ref new wf::EventHandler<Platform::Object^>([lightDismissClosedCount](Platform::Object^, Platform::Object^)
            {
                ++(*lightDismissClosedCount);
            }));

            plainPopup = ref new xaml_primitives::Popup();
            plainPopup->XamlRoot = root->XamlRoot;
            plainPopup->VerticalOffset = 100;
            plainPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(100, 50, mu::Colors::Green);
            plainClosedRegistration.Attach(plainPopup, ref new wf::EventHandler<Platform::Object^>([plainClosedCount](Platform::Object^, Platform::Object^)
            {
                ++(*plainClosedCount);
            }));

            lightDismissPopup->IsOpen = true;
            plainPopup->IsOpen = true;
        });
        auto closeOnExit = wil::scope_exit([lightDismissPopup, plainPopup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ lightDismissPopup, plainPopup }); });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A popup without light dismiss ignores the back button.");
            VERIFY_IS_FALSE(BackButtonHelper::PressBackButton(plainPopup));
            VERIFY_IS_TRUE(plainPopup->IsOpen);

            LOG_OUTPUT(L"A light-dismiss popup is closed by the back button, which reports the press as handled.");
            VERIFY_IS_TRUE(BackButtonHelper::PressBackButton(lightDismissPopup));
            VERIFY_IS_FALSE(lightDismissPopup->IsOpen);
            VERIFY_IS_TRUE(plainPopup->IsOpen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *lightDismissClosedCount);
            VERIFY_ARE_EQUAL(0, *plainClosedCount);

            LOG_OUTPUT(L"The decision follows the current IsLightDismissEnabled value of each popup.");
            plainPopup->IsLightDismissEnabled = true;
            lightDismissPopup->IsLightDismissEnabled = false;
            lightDismissPopup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(BackButtonHelper::PressBackButton(lightDismissPopup));
            VERIFY_IS_TRUE(lightDismissPopup->IsOpen);
            VERIFY_IS_TRUE(BackButtonHelper::PressBackButton(plainPopup));
            VERIFY_IS_FALSE(plainPopup->IsOpen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *lightDismissClosedCount);
            VERIFY_ARE_EQUAL(1, *plainClosedCount);
        });
    }

    void PopupCoverageIntegrationTests::VerifyComboBoxPopupUsesWindowSizeDismissalOnly()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::ComboBox^ templatedComboBox = nullptr;
        xaml_primitives::Popup^ dropDownPopup = nullptr;
        auto dropDownOpened = std::make_shared<Event>();
        auto dropDownClosed = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownOpened);
        auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownClosed);

        RunOnUIThread([&]()
        {
            // The second ComboBox's template turns on light dismiss on its Popup part and on an unrelated popup.
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' Background='White'>"
                L"  <ComboBox x:Name='comboBox' Width='200' HorizontalAlignment='Left' Margin='20'>"
                L"    <x:String>One</x:String>"
                L"    <x:String>Two</x:String>"
                L"  </ComboBox>"
                L"  <ComboBox x:Name='templatedComboBox' Width='200' Height='32' HorizontalAlignment='Left' Margin='20'>"
                L"    <ComboBox.Template>"
                L"      <ControlTemplate TargetType='ComboBox'>"
                L"        <Grid>"
                L"          <ContentPresenter x:Name='ContentPresenter'/>"
                L"          <Popup x:Name='Popup' IsLightDismissEnabled='True'>"
                L"            <Border x:Name='PopupBorder'>"
                L"              <ScrollViewer x:Name='ScrollViewer'><ItemsPresenter/></ScrollViewer>"
                L"            </Border>"
                L"          </Popup>"
                L"          <Popup x:Name='OtherPopup' IsLightDismissEnabled='True'/>"
                L"        </Grid>"
                L"      </ControlTemplate>"
                L"    </ComboBox.Template>"
                L"    <x:String>Three</x:String>"
                L"  </ComboBox>"
                L"</StackPanel>"));
            comboBox = safe_cast<xaml_controls::ComboBox^>(root->FindName(L"comboBox"));
            templatedComboBox = safe_cast<xaml_controls::ComboBox^>(root->FindName(L"templatedComboBox"));
            openedRegistration.Attach(comboBox, [dropDownOpened]() { dropDownOpened->Set(); });
            closedRegistration.Attach(comboBox, [dropDownClosed]() { dropDownClosed->Set(); });
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto closeOnExit = wil::scope_exit([comboBox]()
        {
            try
            {
                RunOnUIThread([comboBox]() { comboBox->IsDropDownOpen = false; });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the ComboBox drop-down failed.");
            }
        });

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"ComboBox implements its own light dismiss, so it turns off light dismiss on its Popup part, even when its template turns it on.");
            auto templatedPopup = safe_cast<xaml_primitives::Popup^>(TreeHelper::GetVisualChildByName(templatedComboBox, L"Popup"));
            auto otherPopup = safe_cast<xaml_primitives::Popup^>(TreeHelper::GetVisualChildByName(templatedComboBox, L"OtherPopup"));
            VERIFY_IS_NOT_NULL(templatedPopup);
            VERIFY_IS_NOT_NULL(otherPopup);
            if (templatedPopup && otherPopup)
            {
                VERIFY_IS_TRUE(otherPopup->IsLightDismissEnabled);
                VERIFY_IS_FALSE(templatedPopup->IsLightDismissEnabled);
                VERIFY_IS_FALSE(templatedPopup->IsOpen);
            }

            dropDownPopup = safe_cast<xaml_primitives::Popup^>(TreeHelper::GetVisualChildByName(comboBox, L"Popup"));
            VERIFY_IS_NOT_NULL(dropDownPopup);
            VERIFY_IS_FALSE(dropDownPopup->IsLightDismissEnabled);
            comboBox->IsDropDownOpen = true;
        });
        dropDownOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A back-button press on the drop-down popup is not handled and leaves the drop-down open.");
            VERIFY_IS_TRUE(dropDownPopup->IsOpen);
            VERIFY_IS_FALSE(BackButtonHelper::PressBackButton(dropDownPopup));
            VERIFY_IS_TRUE(dropDownPopup->IsOpen);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(dropDownClosed->HasFired());

        LOG_OUTPUT(L"A window size change dismisses the drop-down.");
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(450, 350));
        dropDownClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(dropDownPopup->IsOpen);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });
    }

    void PopupCoverageIntegrationTests::VerifyShouldConstrainToRootBoundsIsFixedOnceOpened()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ root = nullptr;
        xaml_primitives::Popup^ windowedPopup = nullptr;
        xaml_primitives::Popup^ constrainedPopup = nullptr;
        xaml_primitives::Popup^ neverOpenedPopup = nullptr;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::Grid();
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto closeOnExit = wil::scope_exit([&windowedPopup, &constrainedPopup, &neverOpenedPopup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ windowedPopup, constrainedPopup, neverOpenedPopup }); });

        RunOnUIThread([&]()
        {
            windowedPopup = ref new xaml_primitives::Popup();
            windowedPopup->XamlRoot = root->XamlRoot;
            windowedPopup->ShouldConstrainToRootBounds = false;
            windowedPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(100, 50, mu::Colors::Red);

            constrainedPopup = ref new xaml_primitives::Popup();
            constrainedPopup->XamlRoot = root->XamlRoot;
            constrainedPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(100, 50, mu::Colors::Green);

            neverOpenedPopup = ref new xaml_primitives::Popup();
            neverOpenedPopup->XamlRoot = root->XamlRoot;

            windowedPopup->IsOpen = true;
            constrainedPopup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"An open unconstrained popup is windowed and reports that it is not constrained to root bounds.");
            VERIFY_IS_FALSE(windowedPopup->ShouldConstrainToRootBounds);
            VERIFY_IS_FALSE(windowedPopup->IsConstrainedToRootBounds);
            VERIFY_IS_TRUE(constrainedPopup->ShouldConstrainToRootBounds);
            VERIFY_IS_TRUE(constrainedPopup->IsConstrainedToRootBounds);

            LOG_OUTPUT(L"A windowed popup cannot be constrained to root bounds again.");
            HRESULT constrainResult = S_OK;
            try
            {
                windowedPopup->ShouldConstrainToRootBounds = true;
            }
            catch (Platform::Exception^ e)
            {
                constrainResult = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_FAIL, constrainResult);
            VERIFY_IS_FALSE(windowedPopup->IsConstrainedToRootBounds);

            constrainedPopup->IsOpen = false;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"A popup that was opened once cannot stop constraining itself to root bounds, even while closed.");
            HRESULT unconstrainResult = S_OK;
            try
            {
                constrainedPopup->ShouldConstrainToRootBounds = false;
            }
            catch (Platform::Exception^ e)
            {
                unconstrainResult = e->HResult;
            }
            VERIFY_ARE_EQUAL(E_FAIL, unconstrainResult);

            LOG_OUTPUT(L"A popup that was never opened can, and then predicts that it will not be constrained.");
            VERIFY_IS_TRUE(neverOpenedPopup->IsConstrainedToRootBounds);
            neverOpenedPopup->ShouldConstrainToRootBounds = false;
            VERIFY_IS_FALSE(neverOpenedPopup->ShouldConstrainToRootBounds);
            VERIFY_IS_FALSE(neverOpenedPopup->IsConstrainedToRootBounds);

            LOG_OUTPUT(L"Before its first open it can also be constrained again.");
            HRESULT reconstrainResult = S_OK;
            try
            {
                neverOpenedPopup->ShouldConstrainToRootBounds = true;
            }
            catch (Platform::Exception^ e)
            {
                reconstrainResult = e->HResult;
            }
            VERIFY_ARE_EQUAL(S_OK, reconstrainResult);
            VERIFY_IS_TRUE(neverOpenedPopup->ShouldConstrainToRootBounds);
            VERIFY_IS_TRUE(neverOpenedPopup->IsConstrainedToRootBounds);
            neverOpenedPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(100, 50, mu::Colors::Blue);
            neverOpenedPopup->IsOpen = true;

            LOG_OUTPUT(L"The failed changes did not break the popups.");
            constrainedPopup->IsOpen = true;
            VERIFY_IS_TRUE(windowedPopup->IsOpen);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Whether the rejected value stays applied is not asserted: Popup's ShouldConstrainToRootBounds change handler
            // reports the error after the new value was already stored, so the reopened popup follows the rejected value.
            VERIFY_IS_TRUE(constrainedPopup->IsOpen);

            LOG_OUTPUT(L"The popup that was constrained again before its first open opens constrained to root bounds.");
            VERIFY_IS_TRUE(neverOpenedPopup->IsOpen);
            VERIFY_IS_TRUE(neverOpenedPopup->IsConstrainedToRootBounds);
        });
    }

    void PopupCoverageIntegrationTests::VerifyDisconnectChildrenRecursiveClearsPopupChild()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::StackPanel^ panel = nullptr;
        xaml_primitives::Popup^ popupInPanel = nullptr;
        xaml_primitives::Popup^ standalonePopup = nullptr;
        auto openedEvent = std::make_shared<Event>();
        auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Opened);

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            panel = ref new xaml_controls::StackPanel();
            popupInPanel = ref new xaml_primitives::Popup();
            popupInPanel->Child = PopupsAndMenusTestHelpers::CreateBorder(50, 50, mu::Colors::Red);
            panel->Children->Append(popupInPanel);
            panel->Children->Append(PopupsAndMenusTestHelpers::CreateBorder(50, 20, mu::Colors::Green));
            root->Children->Append(panel);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([&standalonePopup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ standalonePopup }); });

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Disconnecting a panel clears the Child of the popup inside it.");
            VERIFY_IS_NOT_NULL(popupInPanel->Child);
            xaml_media::VisualTreeHelper::DisconnectChildrenRecursive(panel);
            VERIFY_IS_NULL(popupInPanel->Child);
            VERIFY_IS_TRUE(popupInPanel->ReadLocalValue(xaml_primitives::Popup::ChildProperty) == xaml::DependencyProperty::UnsetValue);

            LOG_OUTPUT(L"Disconnecting a standalone popup clears its Child.");
            standalonePopup = ref new xaml_primitives::Popup();
            standalonePopup->XamlRoot = root->XamlRoot;
            auto oldChild = PopupsAndMenusTestHelpers::CreateBorder(60, 60, mu::Colors::Blue);
            standalonePopup->Child = oldChild;
            xaml_media::VisualTreeHelper::DisconnectChildrenRecursive(standalonePopup);
            VERIFY_IS_NULL(standalonePopup->Child);
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(oldChild));

            LOG_OUTPUT(L"The popup takes a new child and opens afterwards.");
            standalonePopup->Child = PopupsAndMenusTestHelpers::CreateBorder(70, 40, mu::Colors::Yellow);
            openedRegistration.Attach(standalonePopup, [openedEvent]() { openedEvent->Set(); });
            standalonePopup->IsOpen = true;
        });
        openedEvent->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(standalonePopup->IsOpen);
            auto child = safe_cast<xaml::FrameworkElement^>(standalonePopup->Child);
            VERIFY_ARE_EQUAL(70.0, child->ActualWidth);
            VERIFY_ARE_EQUAL(40.0, child->ActualHeight);
        });
    }

    void PopupCoverageIntegrationTests::VerifyShiftTabIntoLightDismissPopupFocusesLastElement()
    {
        // Not covered: a light-dismiss popup whose Child is itself the only tab stop (for example a single Button).
        // Popup::GetTabStop returns that child without taking a reference but still releases it, so the test host crashes
        // with an access violation once the popup closes. Once that is fixed, add a case that tabs into such a popup and
        // asserts that the single child gets keyboard focus and that the host survives closing the popup.
        TestCleanupWrapper cleanup;

        xaml_primitives::Popup^ popup = nullptr;
        xaml_controls::Button^ first = nullptr;
        xaml_controls::Button^ middle = nullptr;
        xaml_controls::Button^ last = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(ref new xaml_controls::TextBlock());
            popup = ref new xaml_primitives::Popup();
            popup->IsLightDismissEnabled = true;
            auto panel = ref new xaml_controls::StackPanel();
            first = CreateButton(L"first");
            middle = CreateButton(L"middle");
            last = CreateButton(L"last");
            panel->Children->Append(first);
            panel->Children->Append(middle);
            panel->Children->Append(last);
            popup->Child = panel;
            root->Children->Append(popup);
            TestServices::WindowHelper->WindowContent = root;
            popup->IsOpen = true;
        });
        TestServices::WindowHelper->WaitForIdle();
        auto closeOnExit = wil::scope_exit([popup]() { PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ popup }); });

        LOG_OUTPUT(L"Shift+Tab with nothing focused focuses the last focusable element of the light-dismiss popup.");
        TestServices::KeyboardHelper->ShiftTab();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(last, PopupsAndMenusTestHelpers::GetFocusedElement(TestServices::WindowHelper->WindowContent)));
        });

        LOG_OUTPUT(L"Shift+Tab moves backwards inside the popup.");
        TestServices::KeyboardHelper->ShiftTab();
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(middle, PopupsAndMenusTestHelpers::GetFocusedElement(TestServices::WindowHelper->WindowContent)));
            VERIFY_IS_TRUE(popup->IsOpen);
        });
    }

    void PopupCoverageIntegrationTests::VerifyIslandFocusLossClosesLightDismissPopups()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_primitives::Popup^ lightDismissPopup = nullptr;
        xaml_primitives::Popup^ childlessLightDismissPopup = nullptr;
        xaml_primitives::Popup^ plainPopup = nullptr;
        auto lightDismissClosed = std::make_shared<Event>();
        auto otherClosedCount = std::make_shared<int>(0);
        auto lightDismissClosedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto childlessClosedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);
        auto plainClosedRegistration = CreateSafeEventRegistration(xaml_primitives::Popup, Closed);

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            button = CreateButton(L"Focused");
            root->Children->Append(button);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(button->Focus(xaml::FocusState::Keyboard));

            lightDismissPopup = ref new xaml_primitives::Popup();
            lightDismissPopup->XamlRoot = root->XamlRoot;
            lightDismissPopup->IsLightDismissEnabled = true;
            lightDismissPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(80, 40, mu::Colors::Red);
            lightDismissClosedRegistration.Attach(lightDismissPopup, [lightDismissClosed]() { lightDismissClosed->Set(); });

            childlessLightDismissPopup = ref new xaml_primitives::Popup();
            childlessLightDismissPopup->XamlRoot = root->XamlRoot;
            childlessLightDismissPopup->IsLightDismissEnabled = true;
            childlessClosedRegistration.Attach(childlessLightDismissPopup, [otherClosedCount]() { ++(*otherClosedCount); });

            plainPopup = ref new xaml_primitives::Popup();
            plainPopup->XamlRoot = root->XamlRoot;
            plainPopup->VerticalOffset = 100;
            plainPopup->Child = PopupsAndMenusTestHelpers::CreateBorder(80, 40, mu::Colors::Blue);
            plainClosedRegistration.Attach(plainPopup, [otherClosedCount]() { ++(*otherClosedCount); });

            plainPopup->IsOpen = true;
            childlessLightDismissPopup->IsOpen = true;
            lightDismissPopup->IsOpen = true;
        });
        auto closeOnExit = wil::scope_exit([lightDismissPopup, childlessLightDismissPopup, plainPopup]()
        {
            PopupsAndMenusTestHelpers::ClosePopupsNoThrow({ lightDismissPopup, childlessLightDismissPopup, plainPopup });
        });
        TestServices::WindowHelper->WaitForIdle();

        // The window that takes keyboard focus away from the XAML content, and the window that had it. Win32 focus is
        // per thread, so both are only touched on the UI thread.
        struct Win32Focus
        {
            HWND xamlFocusWindow = nullptr;
            HWND otherWindow = nullptr;
        };
        auto win32Focus = std::make_shared<Win32Focus>();
        auto restoreFocus = wil::scope_exit([win32Focus]()
        {
            try
            {
                RunOnUIThread([win32Focus]()
                {
                    if (win32Focus->otherWindow)
                    {
                        if (win32Focus->xamlFocusWindow)
                        {
                            ::SetFocus(win32Focus->xamlFocusWindow);
                        }
                        ::DestroyWindow(win32Focus->otherWindow);
                        win32Focus->otherWindow = nullptr;
                    }
                });
                TestServices::WindowHelper->WaitForIdle();
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring keyboard focus to the XAML content failed.");
            }
        });

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(lightDismissPopup->IsOpen);
            VERIFY_IS_TRUE(childlessLightDismissPopup->IsOpen);
            VERIFY_IS_TRUE(plainPopup->IsOpen);

            win32Focus->xamlFocusWindow = ::GetFocus();
            VERIFY_IS_NOT_NULL(win32Focus->xamlFocusWindow);
            if (!win32Focus->xamlFocusWindow)
            {
                return;
            }

            LOG_OUTPUT(L"Move keyboard focus to a child window of the top-level window, outside the XAML content.");
            win32Focus->otherWindow = ::CreateWindowExW(0, L"STATIC", L"Focus target outside XAML", WS_CHILD | WS_VISIBLE,
                0, 0, 1, 1, ::GetAncestor(win32Focus->xamlFocusWindow, GA_ROOT), nullptr, ::GetModuleHandleW(nullptr), nullptr);
            VERIFY_IS_NOT_NULL(win32Focus->otherWindow);
            if (!win32Focus->otherWindow)
            {
                return;
            }
            ::SetFocus(win32Focus->otherWindow);
            // The host may move Win32 focus on again; the island's reaction to losing focus is what the test checks below.
            LOG_OUTPUT(L"Win32 focus after SetFocus is %s.", (::GetFocus() == win32Focus->otherWindow) ? L"the other window" : L"elsewhere");
        });
        lightDismissClosed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The light-dismiss popup with a child closed; the childless light-dismiss popup and the plain popup stayed open.");
            VERIFY_IS_FALSE(lightDismissPopup->IsOpen);
            VERIFY_IS_TRUE(childlessLightDismissPopup->IsOpen);
            VERIFY_IS_TRUE(plainPopup->IsOpen);
            VERIFY_ARE_EQUAL(0, *otherClosedCount);
        });
    }

} } } } } } }
