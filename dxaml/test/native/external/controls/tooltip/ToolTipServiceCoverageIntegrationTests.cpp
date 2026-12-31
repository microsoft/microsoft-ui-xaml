// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ToolTipServiceCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <atomic>
#include <cmath>
#include <limits>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ToolTip {

    namespace
    {
        using PlacementMode = xaml_primitives::PlacementMode;

        // A PlacementRect edge this far from the owner is outside every monitor, so no ToolTip fits beyond it.
        const float c_far = 30000.0f;
        // Size of the placement scenes' ToolTip (non-square and even, so that centring is exact).
        const int c_tipWidth = 160;
        const int c_tipHeight = 60;

        // Opened/Closed counters of one ToolTip. The handlers capture only the shared state; do not move an attached instance.
        struct ToolTipEvents
        {
            std::shared_ptr<Event> opened = std::make_shared<Event>();
            std::shared_ptr<Event> closed = std::make_shared<Event>();
            std::shared_ptr<std::atomic<int>> openedCount = std::make_shared<std::atomic<int>>(0);
            std::shared_ptr<std::atomic<int>> closedCount = std::make_shared<std::atomic<int>>(0);
            SafeEventRegistrationType(xaml_controls::ToolTip, Opened) openedRegistration = CreateSafeEventRegistration(xaml_controls::ToolTip, Opened);
            SafeEventRegistrationType(xaml_controls::ToolTip, Closed) closedRegistration = CreateSafeEventRegistration(xaml_controls::ToolTip, Closed);

            void Attach(xaml_controls::ToolTip^ toolTip)
            {
                auto openedEvent = opened;
                auto openedCounter = openedCount;
                auto closedEvent = closed;
                auto closedCounter = closedCount;
                openedRegistration.Attach(toolTip, [openedEvent, openedCounter]() { ++*openedCounter; openedEvent->Set(); });
                closedRegistration.Attach(toolTip, [closedEvent, closedCounter]() { ++*closedCounter; closedEvent->Set(); });
            }
        };

        struct ToolTipPopupState
        {
            unsigned int openPopups = 0;
            bool found = false;
            bool isOpen = false;
            double x = 0;
            double y = 0;
        };

        // Reads the open popup that hosts the ToolTip. Call on the UI thread.
        ToolTipPopupState ReadToolTipPopup(xaml_controls::ToolTip^ toolTip)
        {
            ToolTipPopupState state;
            auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(TestServices::WindowHelper->WindowContent->XamlRoot);
            state.openPopups = popups->Size;
            for (unsigned int i = 0; i < popups->Size; ++i)
            {
                auto popup = popups->GetAt(i);
                if (ControlHelper::AreSameObject(popup->Child, toolTip))
                {
                    state.found = true;
                    state.x = popup->HorizontalOffset;
                    state.y = popup->VerticalOffset;
                }
            }
            state.isOpen = toolTip->IsOpen;
            return state;
        }

        unsigned int OpenPopupCount()
        {
            unsigned int count = 0;
            RunOnUIThread([&]()
            {
                count = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(TestServices::WindowHelper->WindowContent->XamlRoot)->Size;
            });
            return count;
        }

        // Polls (bounded) until exactly one popup is open and it hosts a ToolTip other than 'exclude'; null on timeout.
        xaml_controls::ToolTip^ WaitForSingleOpenToolTip(xaml_controls::ToolTip^ exclude = nullptr)
        {
            xaml_controls::ToolTip^ result = nullptr;
            for (int attempt = 0; attempt < 100 && result == nullptr; ++attempt)
            {
                RunOnUIThread([&]()
                {
                    auto popups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(TestServices::WindowHelper->WindowContent->XamlRoot);
                    auto toolTip = popups->Size == 1 ? dynamic_cast<xaml_controls::ToolTip^>(popups->GetAt(0)->Child) : nullptr;
                    if (toolTip && !ControlHelper::AreSameObject(toolTip, exclude))
                    {
                        result = toolTip;
                    }
                });
                if (result == nullptr)
                {
                    Sleep(100);
                }
            }
            return result;
        }

        // Polls (bounded) until no popup is open; returns the last count.
        unsigned int WaitForNoOpenPopup()
        {
            unsigned int count = OpenPopupCount();
            for (int attempt = 0; attempt < 50 && count != 0; ++attempt)
            {
                Sleep(100);
                count = OpenPopupCount();
            }
            return count;
        }

        Platform::String^ GetStringContent(xaml_controls::ToolTip^ toolTip)
        {
            Platform::String^ text = nullptr;
            RunOnUIThread([&]()
            {
                auto value = dynamic_cast<wf::IPropertyValue^>(toolTip->Content);
                if (value && value->Type == wf::PropertyType::String)
                {
                    text = value->GetString();
                }
            });
            return text;
        }

        bool EndsWith(Platform::String^ text, wchar_t last)
        {
            return text != nullptr && text->Length() > 0 && text->Data()[text->Length() - 1] == last;
        }

        // Monitor work area in the client DIPs that ToolTip placement uses (edges truncated to integers).
        struct WorkArea
        {
            int left;
            int top;
            int right;
            int bottom;
        };

        WorkArea GetExpectedWorkArea(xaml::UIElement^ element)
        {
            const wf::Rect work = TestServices::WindowHelper->MonitorBounds; // rcWork of the window's monitor, physical pixels.
            float scale = 1.0f;
            RunOnUIThread([&]() { scale = static_cast<float>(element->XamlRoot->RasterizationScale); });

            // Only the island's screen offset is taken from this hook; the expected rect is computed here.
            wf::Rect productRect = {};
            wf::Point screenOffset = {};
            wf::Point targetPoint = {};
            wf::Rect inputPaneRect = {};
            TestServices::WindowHelper->GetAvailableMonitorBounds(element, wf::Point(1, 1), &productRect, &screenOffset, &targetPoint, &inputPaneRect);

            const float left = (work.X - screenOffset.X) / scale;
            const float top = (work.Y - screenOffset.Y) / scale;
            WorkArea area = {
                static_cast<int>(left),
                static_cast<int>(top),
                static_cast<int>(left + work.Width / scale),
                static_cast<int>(top + work.Height / scale) };
            LOG_OUTPUT(L"Work area (%d, %d, %d, %d), scale %f, screen offset (%f, %f), product rect (%f, %f, %f, %f).",
                area.left, area.top, area.right, area.bottom, scale, screenOffset.X, screenOffset.Y,
                productRect.X, productRect.Y, productRect.Width, productRect.Height);
            return area;
        }

        // Sets Placement, then PlacementRect (which re-places the open ToolTip), and reads the popup position.
        ToolTipPopupState PlaceAndRead(xaml_controls::ToolTip^ toolTip, PlacementMode placement, wf::Rect rect)
        {
            ToolTipPopupState state;
            RunOnUIThread([&]()
            {
                toolTip->Placement = placement;
                toolTip->PlacementRect = ref new Platform::Box<wf::Rect>(rect);
                state = ReadToolTipPopup(toolTip);
            });
            LOG_OUTPUT(L"Placement %d, PlacementRect (%.0f, %.0f, %.0f, %.0f): popup at (%.1f, %.1f), %u open popup(s).",
                static_cast<int>(placement), rect.X, rect.Y, rect.Width, rect.Height, state.x, state.y, state.openPopups);
            VERIFY_IS_TRUE(state.found);
            VERIFY_IS_TRUE(state.isOpen);
            VERIFY_ARE_EQUAL(1u, state.openPopups);
            return state;
        }

        void VerifyPopupAt(const ToolTipPopupState& state, int x, int y)
        {
            LOG_OUTPUT(L"Expected popup at (%d, %d).", x, y);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(state.x - x), 1.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(state.y - y), 1.0);
        }

        struct PlacementScene
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::Button^ lead = nullptr;
            xaml_controls::Button^ owner = nullptr;
            xaml_controls::ToolTip^ toolTip = nullptr;
        };

        // A 600x400 root anchored top-left. The ToolTip has a fixed size and zero offsets, so its dock rect is the PlacementRect.
        PlacementScene LoadPlacementScene()
        {
            PlacementScene scene;
            RunOnUIThread([&]()
            {
                scene.root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                    LR"(<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                            Width='600' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top' Background='White'>
                        <StackPanel Orientation='Horizontal' HorizontalAlignment='Left' VerticalAlignment='Top' Margin='30,50,0,0'>
                            <Button x:Name='Lead' Content='Lead' Width='80' Height='40' />
                            <Button x:Name='Owner' Content='Owner' Width='100' Height='40' Margin='200,0,0,0'>
                                <ToolTipService.ToolTip>
                                    <ToolTip x:Name='Tip' Content='Tip' Width='160' Height='60' HorizontalOffset='0' VerticalOffset='0' />
                                </ToolTipService.ToolTip>
                            </Button>
                        </StackPanel>
                    </Grid>)"));
                scene.lead = safe_cast<xaml_controls::Button^>(scene.root->FindName(L"Lead"));
                scene.owner = safe_cast<xaml_controls::Button^>(scene.root->FindName(L"Owner"));
                scene.toolTip = safe_cast<xaml_controls::ToolTip^>(scene.root->FindName(L"Tip"));
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_NOT_NULL(scene.toolTip);
            return scene;
        }

        void OpenByKeyboard(const PlacementScene& scene, ToolTipEvents& events)
        {
            TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
            FocusTestHelper::EnsureFocus(scene.lead, xaml::FocusState::Keyboard);
            TestServices::KeyboardHelper->Tab();
            events.opened->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
        }

        wf::Point GetOrigin(xaml::UIElement^ element)
        {
            wf::Point origin = {};
            RunOnUIThread([&]() { origin = element->TransformToVisual(nullptr)->TransformPoint(wf::Point(0, 0)); });
            return origin;
        }
    }

    bool ToolTipServiceCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ToolTipServiceCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ToolTipServiceCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyKeyboardToolTipFallbackPlacementStaysInWorkArea()
    {
        TestCleanupWrapper cleanup;

        ToolTipEvents tipEvents;
        auto rootSizeChanged = std::make_shared<Event>();
        auto rootSizeChangedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, SizeChanged);

        PlacementScene scene = LoadPlacementScene();
        tipEvents.Attach(scene.toolTip);
        rootSizeChangedRegistration.Attach(scene.root, [rootSizeChanged]() { rootSizeChanged->Set(); });
        const WorkArea work = GetExpectedWorkArea(scene.root);

        OpenByKeyboard(scene, tipEvents);

        const wf::Point ownerOrigin = GetOrigin(scene.owner);
        const int ox = static_cast<int>(ownerOrigin.X);
        const int oy = static_cast<int>(ownerOrigin.Y);
        LOG_OUTPUT(L"Owner origin (%d, %d).", ox, oy);
        VERIFY_IS_TRUE(ox - 80 > work.left && ox + 180 < work.right && oy - 30 > work.top && oy + 30 < work.bottom);

        const float L = c_far;
        // 10 px high rects 10 px inside the work-area top and bottom: the side next to the edge is too small for the ToolTip,
        // so a ToolTip kept on that side and shifted into the work area would cover the rect instead of being beside it.
        const float nearTop = work.top + 10 - ownerOrigin.Y;
        const float nearBottom = work.bottom - 20 - ownerOrigin.Y;
        LOG_OUTPUT(L"Top: 10 px above the rect is too little, so the ToolTip goes below it; for a far rect it is shifted down to the work-area top.");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(0, nearTop, 10, 10)), ox - 75, work.top + 20);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(0, -L, 10, 10)), ox - 75, work.top);

        LOG_OUTPUT(L"Top: neither Top nor Bottom fits a strip taller than the screen, so the ToolTip goes beside the strip, inside the work area.");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(L, -L, 10, 2 * L)), work.right - c_tipWidth, oy - 30);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(-L, -L, 10, 2 * L)), work.left, oy - 30);

        LOG_OUTPUT(L"Top: no side fits a rect covering the screen, so the ToolTip is at the work-area top, centred on the rect.");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(-L, -L, 2 * L, 2 * L)), ox - 80, work.top);

        LOG_OUTPUT(L"Bottom: 10 px below the rect is too little, so the ToolTip goes above it; for a far rect it is shifted up to the work-area bottom.");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Bottom, wf::Rect(0, nearBottom, 10, 10)), ox - 75, work.bottom - 20 - c_tipHeight);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Bottom, wf::Rect(0, L, 10, 10)), ox - 75, work.bottom - c_tipHeight);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Bottom, wf::Rect(-L, -L, 2 * L, 2 * L)), ox - 80, work.bottom - c_tipHeight);

        LOG_OUTPUT(L"Left: neither Left nor Right fits a rect wider than the screen, so the ToolTip goes above it (for a far rect, shifted up to the work-area bottom).");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Left, wf::Rect(-L, nearBottom, 2 * L, 10)), ox - 80, work.bottom - 20 - c_tipHeight);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Left, wf::Rect(-L, L, 2 * L, 10)), ox - 80, work.bottom - c_tipHeight);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Left, wf::Rect(-L, -L, 2 * L, 2 * L)), work.left, oy - 30);

        LOG_OUTPUT(L"Left/Right: no side fits a rect covering the screen whose centre is 10 px inside the work-area top (bottom), so the ToolTip, centred on the rect, would stick out by 20 px; it is shifted into the work area instead.");
        const float centreNearTop = work.top + 10 - ownerOrigin.Y;
        const float centreNearBottom = work.bottom - 10 - ownerOrigin.Y;
        const ToolTipPopupState leftNearTop = PlaceAndRead(scene.toolTip, PlacementMode::Left, wf::Rect(-L, -L, 2 * L, 2 * (centreNearTop + L)));
        VerifyPopupAt(leftNearTop, work.left, work.top);
        const ToolTipPopupState rightNearBottom = PlaceAndRead(scene.toolTip, PlacementMode::Right, wf::Rect(-L, centreNearBottom - L, 2 * L, 2 * L));
        VerifyPopupAt(rightNearBottom, work.right - c_tipWidth, work.bottom - c_tipHeight);
        for (const ToolTipPopupState& state : { leftNearTop, rightNearBottom })
        {
            VERIFY_IS_GREATER_THAN_OR_EQUAL(state.x, work.left - 1.0);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(state.y, work.top - 1.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(state.x + c_tipWidth, work.right + 1.0);
            VERIFY_IS_LESS_THAN_OR_EQUAL(state.y + c_tipHeight, work.bottom + 1.0);
        }

        LOG_OUTPUT(L"Right: Right, Left and Top fail for a wide rect near the top, so the ToolTip goes below it (for a far rect, shifted down to the work-area top).");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Right, wf::Rect(-L, nearTop, 2 * L, 10)), ox - 80, work.top + 20);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Right, wf::Rect(-L, -L, 2 * L, 10)), ox - 80, work.top);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Right, wf::Rect(-L, -L, 2 * L, 2 * L)), work.right - c_tipWidth, oy - 30);

        LOG_OUTPUT(L"Changing Placement alone does not move the open ToolTip; resizing the root re-places it with the new Placement.");
        RunOnUIThread([&]() { scene.toolTip->Placement = PlacementMode::Left; });
        TestServices::WindowHelper->WaitForIdle();
        ToolTipPopupState afterPlacementChange;
        rootSizeChanged->Reset();
        RunOnUIThread([&]()
        {
            afterPlacementChange = ReadToolTipPopup(scene.toolTip);
            scene.root->Width = 500;
        });
        VERIFY_IS_TRUE(afterPlacementChange.found && afterPlacementChange.isOpen);
        VerifyPopupAt(afterPlacementChange, work.right - c_tipWidth, oy - 30);
        rootSizeChanged->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        ToolTipPopupState afterResize;
        RunOnUIThread([&]() { afterResize = ReadToolTipPopup(scene.toolTip); });
        const wf::Point ownerOriginAfterResize = GetOrigin(scene.owner);
        VERIFY_ARE_EQUAL(ownerOrigin.X, ownerOriginAfterResize.X);
        VERIFY_ARE_EQUAL(ownerOrigin.Y, ownerOriginAfterResize.Y);
        VERIFY_IS_TRUE(afterResize.found && afterResize.isOpen);
        VerifyPopupAt(afterResize, work.left, oy - 30);
        VERIFY_ARE_EQUAL(0, tipEvents.closedCount->load());

        LOG_OUTPUT(L"A ToolTip larger than the work area keeps its size but is placed as if shrunk to the work area, so it fits beside a far strip and is pinned to the work-area top-left corner.");
        const double largeWidth = work.right - work.left + 200;
        const double largeHeight = work.bottom - work.top + 200;
        RunOnUIThread([&]()
        {
            scene.toolTip->MaxWidth = std::numeric_limits<double>::infinity();
            scene.toolTip->MaxHeight = std::numeric_limits<double>::infinity();
            scene.toolTip->Width = largeWidth;
            scene.toolTip->Height = largeHeight;
        });
        TestServices::WindowHelper->WaitForIdle();
        double actualWidth = 0;
        double actualHeight = 0;
        RunOnUIThread([&]()
        {
            actualWidth = scene.toolTip->ActualWidth;
            actualHeight = scene.toolTip->ActualHeight;
        });
        LOG_OUTPUT(L"Large ToolTip actual size %f x %f.", actualWidth, actualHeight);
        VERIFY_ARE_EQUAL(largeWidth, actualWidth);
        VERIFY_ARE_EQUAL(largeHeight, actualHeight);
        // Unshrunk, it would not fit beside the strip (Top would leave it 200 px left of the work area), and Top would end 200 px above it.
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(L, -L, 10, 2 * L)), work.left, work.top);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Left, wf::Rect(-L, L, 2 * L, 10)), work.left, work.top);

        TestServices::KeyboardHelper->Tab();
        tipEvents.closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyKeyboardToolTipAxialFallbackFollowsMenuDropAlignment()
    {
        TestCleanupWrapper cleanup;

        BOOL originalRightAligned = FALSE;
        VERIFY_IS_TRUE(!!::SystemParametersInfo(SPI_GETMENUDROPALIGNMENT, 0, &originalRightAligned, 0));
        LOG_OUTPUT(L"SPI_GETMENUDROPALIGNMENT is %d.", originalRightAligned);
        auto restoreAlignment = wil::scope_exit([originalRightAligned]()
        {
            try
            {
                // Session setting: changed and restored without fWinIni, so nothing is persisted or broadcast.
                if (!::SystemParametersInfo(SPI_SETMENUDROPALIGNMENT, originalRightAligned, nullptr, 0))
                {
                    LOG_OUTPUT(L"Restoring SPI_SETMENUDROPALIGNMENT failed: %u.", ::GetLastError());
                }
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: restoring SPI_SETMENUDROPALIGNMENT threw.");
            }
        });

        ToolTipEvents tipEvents;
        PlacementScene scene = LoadPlacementScene();
        tipEvents.Attach(scene.toolTip);
        const WorkArea work = GetExpectedWorkArea(scene.root);

        OpenByKeyboard(scene, tipEvents);
        const wf::Point ownerOrigin = GetOrigin(scene.owner);
        const int ox = static_cast<int>(ownerOrigin.X);
        const int oy = static_cast<int>(ownerOrigin.Y);
        // Both sides of the 10 px strip at the owner have room for the ToolTip.
        VERIFY_IS_TRUE(ox - c_tipWidth > work.left && ox + 10 + c_tipWidth < work.right);

        const float L = c_far;
        auto expectedStripSideX = [&](bool rightAligned) { return rightAligned ? ox + 10 : ox - c_tipWidth; };

        LOG_OUTPUT(L"Neither Top nor Bottom fits a strip taller than the screen: the side follows the menu drop alignment.");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(0, -L, 10, 2 * L)), expectedStripSideX(!!originalRightAligned), oy - 30);

        const BOOL flippedRightAligned = originalRightAligned ? FALSE : TRUE;
        VERIFY_IS_TRUE(!!::SystemParametersInfo(SPI_SETMENUDROPALIGNMENT, flippedRightAligned, nullptr, 0));
        BOOL current = originalRightAligned;
        VERIFY_IS_TRUE(!!::SystemParametersInfo(SPI_GETMENUDROPALIGNMENT, 0, &current, 0));
        VERIFY_ARE_EQUAL(flippedRightAligned, current);

        // A slightly moved strip re-places the open ToolTip.
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(0, -L + 2, 10, 2 * L)), expectedStripSideX(!!flippedRightAligned), oy - 28);

        LOG_OUTPUT(L"With the flipped alignment, far strips get the ToolTip on their side that has room: the preferred side for one, the other side for the other.");
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(L, -L, 10, 2 * L)), work.right - c_tipWidth, oy - 30);
        VerifyPopupAt(PlaceAndRead(scene.toolTip, PlacementMode::Top, wf::Rect(-L, -L, 10, 2 * L)), work.left, oy - 30);

        restoreAlignment.reset();
        VERIFY_IS_TRUE(!!::SystemParametersInfo(SPI_GETMENUDROPALIGNMENT, 0, &current, 0));
        VERIFY_ARE_EQUAL(originalRightAligned, current);

        TestServices::KeyboardHelper->Tab();
        tipEvents.closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyToolTipRegistrationFollowsOwnerReentryAndReplacement()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::StackPanel^ host = nullptr;
        xaml_controls::Button^ lead = nullptr;
        xaml_controls::Button^ tail = nullptr;
        xaml_controls::Button^ acceleratorOwner = nullptr;
        xaml_docs::Hyperlink^ link = nullptr;
        xaml_controls::ToolTip^ tipA = nullptr;
        xaml_controls::ToolTip^ tipB = nullptr;
        ToolTipEvents tipAEvents;
        ToolTipEvents tipBEvents;

        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        HorizontalAlignment='Left' VerticalAlignment='Top' Margin='20'>
                    <Button x:Name='Lead' Content='Lead' />
                    <StackPanel x:Name='Host'>
                        <TextBlock>
                            <Hyperlink x:Name='Link'>
                                <ToolTipService.ToolTip>
                                    <ToolTip x:Name='TipA' Content='A' />
                                </ToolTipService.ToolTip>
                                Link
                            </Hyperlink>
                        </TextBlock>
                        <Button x:Name='AcceleratorOwner' Content='Owner'>
                            <Button.KeyboardAccelerators>
                                <KeyboardAccelerator Modifiers='Control' Key='K' />
                            </Button.KeyboardAccelerators>
                        </Button>
                    </StackPanel>
                    <Button x:Name='Tail' Content='Tail' />
                </StackPanel>)"));
            host = safe_cast<xaml_controls::StackPanel^>(root->FindName(L"Host"));
            lead = safe_cast<xaml_controls::Button^>(root->FindName(L"Lead"));
            tail = safe_cast<xaml_controls::Button^>(root->FindName(L"Tail"));
            acceleratorOwner = safe_cast<xaml_controls::Button^>(root->FindName(L"AcceleratorOwner"));
            link = safe_cast<xaml_docs::Hyperlink^>(root->FindName(L"Link"));
            tipA = safe_cast<xaml_controls::ToolTip^>(root->FindName(L"TipA"));
            tipB = ref new xaml_controls::ToolTip();
            tipB->Content = L"B";
            TestServices::WindowHelper->WindowContent = root;
        });
        VERIFY_IS_NOT_NULL(tipA);
        VERIFY_IS_NOT_NULL(acceleratorOwner);
        tipAEvents.Attach(tipA);
        tipBEvents.Attach(tipB);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        auto tabFromLead = [&]()
        {
            FocusTestHelper::EnsureFocus(lead, xaml::FocusState::Keyboard);
            TestServices::KeyboardHelper->Tab();
        };
        auto focusTailAndWaitForNoPopup = [&]()
        {
            FocusTestHelper::EnsureFocus(tail, xaml::FocusState::Keyboard);
            VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
        };

        LOG_OUTPUT(L"Keyboard focus on the Hyperlink shows its ToolTip A; on the button, the accelerator ToolTip.");
        tabFromLead();
        tipAEvents.opened->WaitForDefault();
        TestServices::KeyboardHelper->Tab();
        tipAEvents.closed->WaitForDefault();
        auto acceleratorTip = WaitForSingleOpenToolTip(tipA);
        VERIFY_IS_NOT_NULL(acceleratorTip);
        Platform::String^ acceleratorTextBefore = GetStringContent(acceleratorTip);
        LOG_OUTPUT(L"Accelerator ToolTip before: %s", acceleratorTextBefore ? acceleratorTextBefore->Data() : L"<null>");
        VERIFY_IS_TRUE(EndsWith(acceleratorTextBefore, L'K'));
        focusTailAndWaitForNoPopup();

        LOG_OUTPUT(L"After replacing the Hyperlink's ToolTip, only the new ToolTip B is shown.");
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetToolTip(link, tipB); });
        tabFromLead();
        tipBEvents.opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1u, OpenPopupCount());
        focusTailAndWaitForNoPopup();
        // Consumed here so that the wait after the next Tab needs a new Closed event.
        tipBEvents.closed->WaitForDefault();

        LOG_OUTPUT(L"The Hyperlink and the button leave and re-enter the tree; the accelerator key changes meanwhile.");
        bool reinserted = false;
        RunOnUIThread([&]()
        {
            unsigned int index = 0;
            if (root->Children->IndexOf(host, &index))
            {
                root->Children->RemoveAt(index);
                acceleratorOwner->KeyboardAccelerators->GetAt(0)->Key = ::Windows::System::VirtualKey::J;
                root->Children->InsertAt(index, host);
                reinserted = true;
            }
        });
        VERIFY_IS_TRUE(reinserted);
        TestServices::WindowHelper->WaitForIdle();

        tabFromLead();
        tipBEvents.opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(1u, OpenPopupCount());
        TestServices::KeyboardHelper->Tab();
        tipBEvents.closed->WaitForDefault();
        acceleratorTip = WaitForSingleOpenToolTip(tipB);
        VERIFY_IS_NOT_NULL(acceleratorTip);
        Platform::String^ acceleratorTextAfter = GetStringContent(acceleratorTip);
        LOG_OUTPUT(L"Accelerator ToolTip after: %s", acceleratorTextAfter ? acceleratorTextAfter->Data() : L"<null>");
        VERIFY_IS_TRUE(EndsWith(acceleratorTextAfter, L'J'));
        focusTailAndWaitForNoPopup();

        LOG_OUTPUT(L"After clearing the Hyperlink's ToolTip, keyboard focus on it shows nothing.");
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetToolTip(link, nullptr); });
        tipBEvents.opened->Reset();
        tabFromLead();
        TestServices::WindowHelper->WaitForIdle();
        bool linkFocused = false;
        RunOnUIThread([&]() { linkFocused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot), link); });
        VERIFY_IS_TRUE(linkFocused);
        VERIFY_IS_FALSE(tipBEvents.opened->WaitForNoThrow(std::chrono::milliseconds(3000)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());

        // Positive control: the next owner still gets its ToolTip.
        TestServices::KeyboardHelper->Tab();
        VERIFY_IS_NOT_NULL(WaitForSingleOpenToolTip());
        focusTailAndWaitForNoPopup();

        VERIFY_ARE_EQUAL(1, tipAEvents.openedCount->load());
        VERIFY_ARE_EQUAL(2, tipBEvents.openedCount->load());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyFrameworkElementToolTipValueIsWrappedOrReusesParentToolTip()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ lead = nullptr;
        xaml_controls::Button^ first = nullptr;
        xaml_controls::Button^ second = nullptr;
        xaml_controls::Button^ tail = nullptr;
        xaml_controls::TextBlock^ firstText = nullptr;
        xaml_controls::TextBlock^ sharedText = nullptr;
        xaml_controls::ToolTip^ sharedTip = nullptr;
        ToolTipEvents sharedTipEvents;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        HorizontalAlignment='Left' VerticalAlignment='Top' Margin='20'>
                    <Button x:Name='Lead' Content='Lead' />
                    <Button Content='Holder' IsTabStop='False'>
                        <ToolTipService.ToolTip>
                            <ToolTip x:Name='SharedTip' Placement='Right'>
                                <TextBlock x:Name='SharedText' Text='Shared' />
                            </ToolTip>
                        </ToolTipService.ToolTip>
                    </Button>
                    <Button x:Name='First' Content='First' />
                    <Button x:Name='Second' Content='Second' />
                    <Button x:Name='Tail' Content='Tail' />
                </StackPanel>)"));
            lead = safe_cast<xaml_controls::Button^>(root->FindName(L"Lead"));
            first = safe_cast<xaml_controls::Button^>(root->FindName(L"First"));
            second = safe_cast<xaml_controls::Button^>(root->FindName(L"Second"));
            tail = safe_cast<xaml_controls::Button^>(root->FindName(L"Tail"));
            sharedTip = safe_cast<xaml_controls::ToolTip^>(root->FindName(L"SharedTip"));
            sharedText = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"SharedText"));

            firstText = ref new xaml_controls::TextBlock();
            firstText->Text = L"One";
            xaml_controls::ToolTipService::SetToolTip(first, firstText);

            TestServices::WindowHelper->WindowContent = root;
        });
        VERIFY_IS_NOT_NULL(sharedText);
        sharedTipEvents.Attach(sharedTip);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        LOG_OUTPUT(L"While its ToolTip is open, the ToolTip's TextBlock becomes the ToolTipService.ToolTip value of another button.");
        RunOnUIThread([&]() { sharedTip->IsOpen = true; });
        sharedTipEvents.opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        bool sharedTextParentIsTip = false;
        bool setSucceeded = false;
        RunOnUIThread([&]()
        {
            sharedTextParentIsTip = ControlHelper::AreSameObject(sharedText->Parent, sharedTip);
            try
            {
                xaml_controls::ToolTipService::SetToolTip(second, sharedText);
                setSucceeded = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"SetToolTip failed: 0x%08x.", e->HResult);
            }
            sharedTip->IsOpen = false;
        });
        VERIFY_IS_TRUE(sharedTextParentIsTip);
        VERIFY_IS_TRUE(setSucceeded);
        sharedTipEvents.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"A parentless TextBlock is shown inside a new ToolTip.");
        FocusTestHelper::EnsureFocus(lead, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->Tab();
        auto wrapper = WaitForSingleOpenToolTip();
        VERIFY_IS_NOT_NULL(wrapper);
        TestServices::WindowHelper->WaitForIdle();
        bool wrapsFirstText = false;
        bool firstTextParentIsWrapper = false;
        bool wrapperIsSharedTip = true;
        bool firstValueUnchanged = false;
        // The TextBlock reports its parent once the opened popup has brought it into the live tree.
        for (int attempt = 0; attempt < 20 && !firstTextParentIsWrapper; ++attempt)
        {
            RunOnUIThread([&]()
            {
                wrapsFirstText = ControlHelper::AreSameObject(wrapper->Content, firstText);
                firstTextParentIsWrapper = ControlHelper::AreSameObject(firstText->Parent, wrapper);
                wrapperIsSharedTip = ControlHelper::AreSameObject(wrapper, sharedTip);
                firstValueUnchanged = ControlHelper::AreSameObject(xaml_controls::ToolTipService::GetToolTip(first), firstText);
            });
            if (!firstTextParentIsWrapper)
            {
                Sleep(100);
            }
        }
        VERIFY_IS_TRUE(wrapsFirstText);
        VERIFY_IS_TRUE(firstTextParentIsWrapper);
        VERIFY_IS_FALSE(wrapperIsSharedTip);
        VERIFY_IS_TRUE(firstValueUnchanged);
        VERIFY_ARE_EQUAL(1, sharedTipEvents.openedCount->load());

        LOG_OUTPUT(L"The button whose value is the ToolTip's TextBlock shows that ToolTip itself.");
        sharedTipEvents.opened->Reset();
        TestServices::KeyboardHelper->Tab();
        sharedTipEvents.opened->WaitForDefault();
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(WaitForSingleOpenToolTip(wrapper), sharedTip));
        ToolTipPopupState sharedState;
        bool secondValueUnchanged = false;
        bool sharedTextStillInTip = false;
        RunOnUIThread([&]()
        {
            sharedState = ReadToolTipPopup(sharedTip);
            secondValueUnchanged = ControlHelper::AreSameObject(xaml_controls::ToolTipService::GetToolTip(second), sharedText);
            sharedTextStillInTip = ControlHelper::AreSameObject(sharedTip->Content, sharedText);
        });
        VERIFY_IS_TRUE(sharedState.found && sharedState.isOpen);
        VERIFY_ARE_EQUAL(1u, sharedState.openPopups);
        VERIFY_IS_TRUE(secondValueUnchanged);
        VERIFY_IS_TRUE(sharedTextStillInTip);
        VERIFY_ARE_EQUAL(2, sharedTipEvents.openedCount->load());

        sharedTipEvents.closed->Reset();
        FocusTestHelper::EnsureFocus(tail, xaml::FocusState::Keyboard);
        sharedTipEvents.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyCtrlDismissesOnlyAutomaticToolTipNotProgrammaticOne()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ lead = nullptr;
        xaml_controls::ToolTip^ programmaticTip = nullptr;
        xaml_controls::ToolTip^ automaticTip = nullptr;
        ToolTipEvents programmaticEvents;
        ToolTipEvents automaticEvents;
        auto ctrlReleased = std::make_shared<Event>();

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                LR"(<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                        HorizontalAlignment='Left' VerticalAlignment='Top' Margin='20,80,0,0'>
                    <Button x:Name='Lead' Content='Lead' />
                    <Button Content='Programmatic' IsTabStop='False'>
                        <ToolTipService.ToolTip>
                            <ToolTip x:Name='ProgrammaticTip' Content='Programmatic' Placement='Right' />
                        </ToolTipService.ToolTip>
                    </Button>
                    <Button Content='Automatic'>
                        <ToolTipService.ToolTip>
                            <ToolTip x:Name='AutomaticTip' Content='Automatic' Placement='Bottom' />
                        </ToolTipService.ToolTip>
                    </Button>
                </StackPanel>)"));
            lead = safe_cast<xaml_controls::Button^>(root->FindName(L"Lead"));
            programmaticTip = safe_cast<xaml_controls::ToolTip^>(root->FindName(L"ProgrammaticTip"));
            automaticTip = safe_cast<xaml_controls::ToolTip^>(root->FindName(L"AutomaticTip"));
            root->AddHandler(xaml::UIElement::KeyUpEvent, ref new xaml_input::KeyEventHandler(
                [ctrlReleased](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
            {
                if (args->Key == ::Windows::System::VirtualKey::Control)
                {
                    ctrlReleased->Set();
                }
            }), true);
            TestServices::WindowHelper->WindowContent = root;
        });
        VERIFY_IS_NOT_NULL(programmaticTip);
        VERIFY_IS_NOT_NULL(automaticTip);
        programmaticEvents.Attach(programmaticTip);
        automaticEvents.Attach(automaticTip);
        TestServices::WindowHelper->WaitForIdle();
        auto closeProgrammaticTip = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { programmaticTip->IsOpen = false; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: closing the programmatic ToolTip failed.");
            }
        });

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        FocusTestHelper::EnsureFocus(lead, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { programmaticTip->IsOpen = true; });
        programmaticEvents.opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();

        auto verifyProgrammaticTipStillOpen = [&]()
        {
            VERIFY_IS_FALSE(programmaticEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1000)));
            ToolTipPopupState state;
            RunOnUIThread([&]() { state = ReadToolTipPopup(programmaticTip); });
            VERIFY_IS_TRUE(state.found && state.isOpen);
            VERIFY_ARE_EQUAL(0, programmaticEvents.closedCount->load());
        };

        LOG_OUTPUT(L"Ctrl with only the programmatic ToolTip open leaves it open.");
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrlscan#$u$_ctrlscan");
        // Positive control: the Ctrl release reached the tree, where the ToolTip's key handlers see it too.
        ctrlReleased->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        verifyProgrammaticTipStillOpen();
        VERIFY_ARE_EQUAL(1u, OpenPopupCount());

        LOG_OUTPUT(L"Ctrl closes the automatic ToolTip opened by keyboard focus, and only that one.");
        TestServices::KeyboardHelper->Tab();
        automaticEvents.opened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(2u, OpenPopupCount());
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrlscan#$u$_ctrlscan");
        automaticEvents.closed->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
        verifyProgrammaticTipStillOpen();
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(WaitForSingleOpenToolTip(automaticTip), programmaticTip));

        closeProgrammaticTip.reset();
        programmaticEvents.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyHyperlinkToolTipSetBeforeAttachingCanBeCleared()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ lead = nullptr;
        xaml_controls::Button^ tail = nullptr;
        xaml_docs::Hyperlink^ hyperlink = nullptr;
        RunOnUIThread([&]()
        {
            hyperlink = ref new xaml_docs::Hyperlink();
            auto run = ref new xaml_docs::Run();
            run->Text = L"Link";
            hyperlink->Inlines->Append(run);

            LOG_OUTPUT(L"Setting the tooltip while the Hyperlink has no containing element, so it is never registered.");
            xaml_controls::ToolTipService::SetToolTip(hyperlink, L"Tooltip");

            auto paragraph = ref new xaml_docs::Paragraph();
            paragraph->Inlines->Append(hyperlink);
            auto text = ref new xaml_controls::RichTextBlock();
            text->Blocks->Append(paragraph);

            LOG_OUTPUT(L"Clearing the tooltip now that the Hyperlink has a containing element.");
            xaml_controls::ToolTipService::SetToolTip(hyperlink, nullptr);
            VERIFY_IS_NULL(xaml_controls::ToolTipService::GetToolTip(hyperlink));

            xaml_controls::ToolTipService::SetToolTip(hyperlink, L"First");
            xaml_controls::ToolTipService::SetToolTip(hyperlink, L"Second");

            lead = ref new xaml_controls::Button();
            lead->Content = L"Lead";
            tail = ref new xaml_controls::Button();
            tail->Content = L"Tail";
            root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Children->Append(lead);
            root->Children->Append(text);
            root->Children->Append(tail);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        auto tabFromLead = [&]()
        {
            FocusTestHelper::EnsureFocus(lead, xaml::FocusState::Keyboard);
            TestServices::KeyboardHelper->Tab();
        };

        LOG_OUTPUT(L"Keyboard focus on the Hyperlink shows the replacement tooltip.");
        tabFromLead();
        auto toolTip = WaitForSingleOpenToolTip();
        VERIFY_IS_NOT_NULL(toolTip);
        Platform::String^ shownText = GetStringContent(toolTip);
        LOG_OUTPUT(L"Shown tooltip: %s", shownText ? shownText->Data() : L"<null>");
        VERIFY_ARE_EQUAL(ref new Platform::String(L"Second"), shownText);
        FocusTestHelper::EnsureFocus(tail, xaml::FocusState::Keyboard);
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"After clearing the tooltip, keyboard focus on the Hyperlink shows nothing.");
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetToolTip(hyperlink, nullptr); });
        tabFromLead();
        TestServices::WindowHelper->WaitForIdle();
        bool linkFocused = false;
        RunOnUIThread([&]() { linkFocused = ControlHelper::AreSameObject(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot), hyperlink); });
        VERIFY_IS_TRUE(linkFocused);
        for (int attempt = 0; attempt < 30; ++attempt)
        {
            VERIFY_ARE_EQUAL(0u, OpenPopupCount());
            Sleep(100);
        }
    }

#ifdef MUX_PRERELEASE
    void ToolTipServiceCoverageIntegrationTests::VerifyWpfParityAttachedPropertyDefaultsValidationAndClearValue()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto button = ref new xaml_controls::Button();

            // Static DependencyProperty accessors must be exposed.
            VERIFY_IS_NOT_NULL(xaml_controls::ToolTipService::InitialShowDelayProperty);
            VERIFY_IS_NOT_NULL(xaml_controls::ToolTipService::ShowDurationProperty);
            VERIFY_IS_NOT_NULL(xaml_controls::ToolTipService::BetweenShowDelayProperty);
            VERIFY_IS_NOT_NULL(xaml_controls::ToolTipService::IsEnabledProperty);
            VERIFY_IS_NOT_NULL(xaml_controls::ToolTipService::ShowOnDisabledProperty);

            // Default values via typed getters and DependencyObject.GetValue.
            VERIFY_ARE_EQUAL(1000, xaml_controls::ToolTipService::GetInitialShowDelay(button));
            VERIFY_ARE_EQUAL(INT_MAX, xaml_controls::ToolTipService::GetShowDuration(button));
            VERIFY_ARE_EQUAL(200, xaml_controls::ToolTipService::GetBetweenShowDelay(button));
            VERIFY_IS_TRUE(xaml_controls::ToolTipService::GetIsEnabled(button));
            VERIFY_IS_FALSE(xaml_controls::ToolTipService::GetShowOnDisabled(button));

            VERIFY_ARE_EQUAL(1000, safe_cast<int>(button->GetValue(xaml_controls::ToolTipService::InitialShowDelayProperty)));
            VERIFY_ARE_EQUAL(INT_MAX, safe_cast<int>(button->GetValue(xaml_controls::ToolTipService::ShowDurationProperty)));
            VERIFY_ARE_EQUAL(200, safe_cast<int>(button->GetValue(xaml_controls::ToolTipService::BetweenShowDelayProperty)));
            VERIFY_IS_TRUE(safe_cast<bool>(button->GetValue(xaml_controls::ToolTipService::IsEnabledProperty)));
            VERIFY_IS_FALSE(safe_cast<bool>(button->GetValue(xaml_controls::ToolTipService::ShowOnDisabledProperty)));

            // Valid values including 0 must succeed.
            xaml_controls::ToolTipService::SetInitialShowDelay(button, 0);
            xaml_controls::ToolTipService::SetShowDuration(button, 0);
            xaml_controls::ToolTipService::SetBetweenShowDelay(button, 0);
            VERIFY_ARE_EQUAL(0, xaml_controls::ToolTipService::GetInitialShowDelay(button));
            VERIFY_ARE_EQUAL(0, xaml_controls::ToolTipService::GetShowDuration(button));
            VERIFY_ARE_EQUAL(0, xaml_controls::ToolTipService::GetBetweenShowDelay(button));

            xaml_controls::ToolTipService::SetInitialShowDelay(button, 250);
            xaml_controls::ToolTipService::SetShowDuration(button, 3000);
            xaml_controls::ToolTipService::SetBetweenShowDelay(button, 450);
            xaml_controls::ToolTipService::SetIsEnabled(button, false);
            xaml_controls::ToolTipService::SetShowOnDisabled(button, true);

            // Negative values must fail with E_INVALIDARG via both typed setters and boxed SetValue, preserving prior values.
            auto isInvalidArg = [](Platform::Exception^ e) { return e->HResult == E_INVALIDARG; };

            VERIFY_THROWS_SPECIFIC_WINRT(xaml_controls::ToolTipService::SetInitialShowDelay(button, -1), Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(xaml_controls::ToolTipService::SetInitialShowDelay(button, INT_MIN), Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(button->SetValue(xaml_controls::ToolTipService::InitialShowDelayProperty, ref new Platform::Box<int>(-1)), Platform::Exception^, isInvalidArg);

            VERIFY_THROWS_SPECIFIC_WINRT(xaml_controls::ToolTipService::SetShowDuration(button, -1), Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(xaml_controls::ToolTipService::SetShowDuration(button, INT_MIN), Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(button->SetValue(xaml_controls::ToolTipService::ShowDurationProperty, ref new Platform::Box<int>(-5)), Platform::Exception^, isInvalidArg);

            VERIFY_THROWS_SPECIFIC_WINRT(xaml_controls::ToolTipService::SetBetweenShowDelay(button, -1), Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(xaml_controls::ToolTipService::SetBetweenShowDelay(button, INT_MIN), Platform::Exception^, isInvalidArg);
            VERIFY_THROWS_SPECIFIC_WINRT(button->SetValue(xaml_controls::ToolTipService::BetweenShowDelayProperty, ref new Platform::Box<int>(-10)), Platform::Exception^, isInvalidArg);

            VERIFY_ARE_EQUAL(250, xaml_controls::ToolTipService::GetInitialShowDelay(button));
            VERIFY_ARE_EQUAL(3000, xaml_controls::ToolTipService::GetShowDuration(button));
            VERIFY_ARE_EQUAL(450, xaml_controls::ToolTipService::GetBetweenShowDelay(button));
            VERIFY_IS_FALSE(xaml_controls::ToolTipService::GetIsEnabled(button));
            VERIFY_IS_TRUE(xaml_controls::ToolTipService::GetShowOnDisabled(button));

            // ClearValue must restore all defaults.
            button->ClearValue(xaml_controls::ToolTipService::InitialShowDelayProperty);
            button->ClearValue(xaml_controls::ToolTipService::ShowDurationProperty);
            button->ClearValue(xaml_controls::ToolTipService::BetweenShowDelayProperty);
            button->ClearValue(xaml_controls::ToolTipService::IsEnabledProperty);
            button->ClearValue(xaml_controls::ToolTipService::ShowOnDisabledProperty);

            VERIFY_ARE_EQUAL(1000, xaml_controls::ToolTipService::GetInitialShowDelay(button));
            VERIFY_ARE_EQUAL(INT_MAX, xaml_controls::ToolTipService::GetShowDuration(button));
            VERIFY_ARE_EQUAL(200, xaml_controls::ToolTipService::GetBetweenShowDelay(button));
            VERIFY_IS_TRUE(xaml_controls::ToolTipService::GetIsEnabled(button));
            VERIFY_IS_FALSE(xaml_controls::ToolTipService::GetShowOnDisabled(button));
        });
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyIsEnabledSuppressesAndClosesAutomaticToolTip()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ lead = nullptr;
        xaml_controls::Button^ target = nullptr;
        xaml_controls::ToolTip^ tip = nullptr;
        ToolTipEvents tipEvents;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Margin = xaml::Thickness{ 40, 80, 0, 0 };
            root->Spacing = 20;

            lead = ref new xaml_controls::Button();
            lead->Content = L"Lead";
            lead->Width = 120;
            lead->Height = 40;

            target = ref new xaml_controls::Button();
            target->Content = L"Target";
            target->Width = 120;
            target->Height = 40;

            tip = ref new xaml_controls::ToolTip();
            tip->Content = L"Controlled tip";
            xaml_controls::ToolTipService::SetToolTip(target, tip);
            xaml_controls::ToolTipService::SetInitialShowDelay(target, 100);
            xaml_controls::ToolTipService::SetIsEnabled(target, false);

            root->Children->Append(lead);
            root->Children->Append(target);
            TestServices::WindowHelper->WindowContent = root;
        });

        tipEvents.Attach(tip);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        LOG_OUTPUT(L"With ToolTipService.IsEnabled=False, mouse hover does not open the tooltip.");
        TestServices::InputHelper->MoveMouse(target);
        VERIFY_IS_FALSE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(600)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());

        LOG_OUTPUT(L"With ToolTipService.IsEnabled=False, keyboard focus does not open the tooltip.");
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        FocusTestHelper::EnsureFocus(lead, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->Tab();
        VERIFY_IS_FALSE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(600)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());

        LOG_OUTPUT(L"Enabling ToolTipService.IsEnabled allows hover to open the tooltip.");
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetIsEnabled(target, true); });
        TestServices::InputHelper->MoveMouse(target);
        tipEvents.opened->WaitForDefault();
        VERIFY_ARE_EQUAL(1u, OpenPopupCount());

        LOG_OUTPUT(L"Toggling ToolTipService.IsEnabled=False while open immediately closes the tooltip.");
        tipEvents.closed->Reset();
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetIsEnabled(target, false); });
        tipEvents.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"Toggling ToolTipService.IsEnabled=False while pending cancels the opening timer.");
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        TestServices::WindowHelper->WaitForIdle();
        tipEvents.opened->Reset();
        RunOnUIThread([&]()
        {
            xaml_controls::ToolTipService::SetBetweenShowDelay(target, 0);
            xaml_controls::ToolTipService::SetInitialShowDelay(target, 800);
            xaml_controls::ToolTipService::SetIsEnabled(target, true);
        });
        Sleep(250); // Ensure outside any prior BetweenShowDelay window.
        TestServices::InputHelper->MoveMouse(target);
        Sleep(150);
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetIsEnabled(target, false); });
        VERIFY_IS_FALSE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1000)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyInitialShowDelayAndShowDurationControlTiming()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ fastButton = nullptr;
        xaml_controls::Button^ slowButton = nullptr;
        xaml_controls::ToolTip^ fastTip = nullptr;
        xaml_controls::ToolTip^ slowTip = nullptr;
        ToolTipEvents fastEvents;
        ToolTipEvents slowEvents;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Margin = xaml::Thickness{ 40, 80, 0, 0 };
            root->Spacing = 30;

            fastButton = ref new xaml_controls::Button();
            fastButton->Content = L"Fast";
            fastButton->Width = 140;
            fastButton->Height = 40;
            fastTip = ref new xaml_controls::ToolTip();
            fastTip->Content = L"Fast tip";
            xaml_controls::ToolTipService::SetToolTip(fastButton, fastTip);
            xaml_controls::ToolTipService::SetInitialShowDelay(fastButton, 80);
            xaml_controls::ToolTipService::SetShowDuration(fastButton, 350);
            xaml_controls::ToolTipService::SetBetweenShowDelay(fastButton, 0);

            slowButton = ref new xaml_controls::Button();
            slowButton->Content = L"Slow";
            slowButton->Width = 140;
            slowButton->Height = 40;
            slowTip = ref new xaml_controls::ToolTip();
            slowTip->Content = L"Slow tip";
            xaml_controls::ToolTipService::SetToolTip(slowButton, slowTip);
            xaml_controls::ToolTipService::SetInitialShowDelay(slowButton, 1400);

            root->Children->Append(fastButton);
            root->Children->Append(slowButton);
            TestServices::WindowHelper->WindowContent = root;
        });

        fastEvents.Attach(fastTip);
        slowEvents.Attach(slowTip);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        Sleep(250);

        LOG_OUTPUT(L"Fast button opens quickly (InitialShowDelay=80) and auto-closes (ShowDuration=350) while mouse stays over it.");
        TestServices::InputHelper->MoveMouse(fastButton);
        VERIFY_IS_TRUE(fastEvents.opened->WaitForNoThrow(std::chrono::milliseconds(600)));
        VERIFY_IS_TRUE(fastEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1200)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"Slow button (InitialShowDelay=1400) does not open within 500ms, then opens after delay and stays open with unset ShowDuration.");
        TestServices::InputHelper->MoveMouse(slowButton);
        VERIFY_IS_FALSE(slowEvents.opened->WaitForNoThrow(std::chrono::milliseconds(500)));
        VERIFY_IS_TRUE(slowEvents.opened->WaitForNoThrow(std::chrono::milliseconds(2000)));
        // Unset ShowDuration must preserve safe-zone behavior without premature auto-close.
        VERIFY_IS_FALSE(slowEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1200)));
        VERIFY_ARE_EQUAL(1u, OpenPopupCount());

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        slowEvents.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyBetweenShowDelayControlsReshowWindow()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ buttonA = nullptr;
        xaml_controls::Button^ buttonB = nullptr;
        xaml_controls::Button^ buttonC = nullptr;
        xaml_controls::ToolTip^ tipA = nullptr;
        xaml_controls::ToolTip^ tipB = nullptr;
        xaml_controls::ToolTip^ tipC = nullptr;
        ToolTipEvents eventsA;
        ToolTipEvents eventsB;
        ToolTipEvents eventsC;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Margin = xaml::Thickness{ 40, 80, 0, 0 };
            root->Spacing = 40;

            buttonA = ref new xaml_controls::Button();
            buttonA->Content = L"Button A";
            buttonA->Width = 140;
            buttonA->Height = 40;
            tipA = ref new xaml_controls::ToolTip();
            tipA->Content = L"Tip A";
            xaml_controls::ToolTipService::SetToolTip(buttonA, tipA);
            xaml_controls::ToolTipService::SetInitialShowDelay(buttonA, 50);
            xaml_controls::ToolTipService::SetBetweenShowDelay(buttonA, 5000);

            buttonB = ref new xaml_controls::Button();
            buttonB->Content = L"Button B";
            buttonB->Width = 140;
            buttonB->Height = 40;
            tipB = ref new xaml_controls::ToolTip();
            tipB->Content = L"Tip B";
            xaml_controls::ToolTipService::SetToolTip(buttonB, tipB);
            xaml_controls::ToolTipService::SetInitialShowDelay(buttonB, 2500);

            // Button C leaves InitialShowDelay unset to verify BetweenShowDelay immediate reshow works without it.
            buttonC = ref new xaml_controls::Button();
            buttonC->Content = L"Button C";
            buttonC->Width = 140;
            buttonC->Height = 40;
            tipC = ref new xaml_controls::ToolTip();
            tipC->Content = L"Tip C";
            xaml_controls::ToolTipService::SetToolTip(buttonC, tipC);

            root->Children->Append(buttonA);
            root->Children->Append(buttonB);
            root->Children->Append(buttonC);
            TestServices::WindowHelper->WindowContent = root;
        });

        eventsA.Attach(tipA);
        eventsB.Attach(tipB);
        eventsC.Attach(tipC);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(5, 5));
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Open Tip A, close it, then move to Button B within BetweenShowDelay=5000 -> Tip B reshows immediately.");
        TestServices::InputHelper->MoveMouse(buttonA);
        eventsA.opened->WaitForDefault();

        eventsA.closed->Reset();
        TestServices::InputHelper->MoveMouse(wf::Point(5, 5));
        eventsA.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        eventsB.opened->Reset();
        TestServices::InputHelper->MoveMouse(buttonB);
        VERIFY_IS_TRUE(eventsB.opened->WaitForNoThrow(std::chrono::milliseconds(1200)));

        eventsB.closed->Reset();
        TestServices::InputHelper->MoveMouse(wf::Point(5, 5));
        eventsB.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"Open Tip A (BetweenShowDelay=5000), close it, then move to Button C (unset InitialShowDelay) -> Tip C reshows immediately.");
        ULONG originalHoverTime = 0;
        VERIFY_IS_TRUE(!!::SystemParametersInfo(SPI_GETMOUSEHOVERTIME, 0, &originalHoverTime, 0));
        VERIFY_IS_TRUE(!!::SystemParametersInfo(SPI_SETMOUSEHOVERTIME, 1200, nullptr, 0));
        auto restoreHoverTime = wil::scope_exit([originalHoverTime]()
        {
            ::SystemParametersInfo(SPI_SETMOUSEHOVERTIME, originalHoverTime, nullptr, 0);
        });

        eventsA.opened->Reset();
        TestServices::InputHelper->MoveMouse(buttonA);
        eventsA.opened->WaitForDefault();

        eventsA.closed->Reset();
        TestServices::InputHelper->MoveMouse(wf::Point(5, 5));
        eventsA.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        eventsC.opened->Reset();
        TestServices::InputHelper->MoveMouse(buttonC);
        VERIFY_IS_TRUE(eventsC.opened->WaitForNoThrow(std::chrono::milliseconds(1200)));

        eventsC.closed->Reset();
        TestServices::InputHelper->MoveMouse(wf::Point(5, 5));
        eventsC.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
        restoreHoverTime.reset();

        LOG_OUTPUT(L"With BetweenShowDelay=0 on Button A, moving to Button B waits for Button B's full InitialShowDelay=2500.");
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetBetweenShowDelay(buttonA, 0); });
        eventsA.opened->Reset();
        TestServices::InputHelper->MoveMouse(buttonA);
        eventsA.opened->WaitForDefault();

        eventsA.closed->Reset();
        TestServices::InputHelper->MoveMouse(wf::Point(5, 5));
        eventsA.closed->WaitForDefault();

        eventsB.opened->Reset();
        TestServices::InputHelper->MoveMouse(buttonB);
        VERIFY_IS_FALSE(eventsB.opened->WaitForNoThrow(std::chrono::milliseconds(700)));
        VERIFY_IS_TRUE(eventsB.opened->WaitForNoThrow(std::chrono::milliseconds(3000)));

        TestServices::InputHelper->MoveMouse(wf::Point(5, 5));
        eventsB.closed->Reset();
        eventsB.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyShowOnDisabledShowsToolTipOnDisabledControlWithoutEnablingClicks()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ disabledDefaultButton = nullptr;
        xaml_controls::Button^ disabledShowButton = nullptr;
        xaml_controls::ToolTip^ defaultTip = nullptr;
        xaml_controls::ToolTip^ showTip = nullptr;
        ToolTipEvents defaultEvents;
        ToolTipEvents showEvents;
        auto clickCount = std::make_shared<std::atomic<int>>(0);

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Margin = xaml::Thickness{ 40, 80, 0, 0 };
            root->Spacing = 40;

            disabledDefaultButton = ref new xaml_controls::Button();
            disabledDefaultButton->Content = L"Disabled Default";
            disabledDefaultButton->Width = 180;
            disabledDefaultButton->Height = 40;
            disabledDefaultButton->IsEnabled = false;
            defaultTip = ref new xaml_controls::ToolTip();
            defaultTip->Content = L"Should not show";
            xaml_controls::ToolTipService::SetToolTip(disabledDefaultButton, defaultTip);
            xaml_controls::ToolTipService::SetInitialShowDelay(disabledDefaultButton, 80);

            disabledShowButton = ref new xaml_controls::Button();
            disabledShowButton->Content = L"Disabled ShowOnDisabled";
            disabledShowButton->Width = 200;
            disabledShowButton->Height = 40;
            disabledShowButton->IsEnabled = false;
            disabledShowButton->Click += ref new xaml::RoutedEventHandler([clickCount](Platform::Object^, xaml::RoutedEventArgs^)
            {
                ++*clickCount;
            });
            showTip = ref new xaml_controls::ToolTip();
            showTip->Content = L"Shown on disabled";
            xaml_controls::ToolTipService::SetToolTip(disabledShowButton, showTip);
            xaml_controls::ToolTipService::SetInitialShowDelay(disabledShowButton, 80);
            xaml_controls::ToolTipService::SetShowOnDisabled(disabledShowButton, true);

            root->Children->Append(disabledDefaultButton);
            root->Children->Append(disabledShowButton);
            TestServices::WindowHelper->WindowContent = root;
        });

        defaultEvents.Attach(defaultTip);
        showEvents.Attach(showTip);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        LOG_OUTPUT(L"Disabled button with ShowOnDisabled=False (default) does not open its tooltip.");
        TestServices::InputHelper->MoveMouse(disabledDefaultButton);
        VERIFY_IS_FALSE(defaultEvents.opened->WaitForNoThrow(std::chrono::milliseconds(500)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());

        LOG_OUTPUT(L"Disabled button with ShowOnDisabled=True opens its tooltip on hover.");
        TestServices::InputHelper->MoveMouse(disabledShowButton);
        VERIFY_IS_TRUE(showEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1000)));
        VERIFY_ARE_EQUAL(1u, OpenPopupCount());

        LOG_OUTPUT(L"Clicking the disabled button must not raise Click.");
        TestServices::InputHelper->LeftMouseClick(disabledShowButton);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, clickCount->load());

        LOG_OUTPUT(L"Moving mouse away from the disabled button closes its tooltip.");
        showEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        showEvents.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"Toggling ShowOnDisabled=False while open immediately closes the disabled button's tooltip.");
        TestServices::WindowHelper->WaitForIdle();
        showEvents.opened->Reset();
        TestServices::InputHelper->MoveMouse(disabledShowButton);
        VERIFY_IS_TRUE(showEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1500)));
        showEvents.closed->Reset();
        RunOnUIThread([&]() { xaml_controls::ToolTipService::SetShowOnDisabled(disabledShowButton, false); });
        showEvents.closed->WaitForDefault();
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"ToolTipService.IsEnabled=False overrides ShowOnDisabled=True.");
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        TestServices::WindowHelper->WaitForIdle();
        showEvents.opened->Reset();
        RunOnUIThread([&]()
        {
            xaml_controls::ToolTipService::SetShowOnDisabled(disabledShowButton, true);
            xaml_controls::ToolTipService::SetIsEnabled(disabledShowButton, false);
        });
        TestServices::InputHelper->MoveMouse(disabledShowButton);
        VERIFY_IS_FALSE(showEvents.opened->WaitForNoThrow(std::chrono::milliseconds(500)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyShowOnDisabledReopensAfterShowDurationAndRespectsOcclusion()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Grid^ hostGrid = nullptr;
        xaml_controls::Button^ disabledButton = nullptr;
        xaml_controls::Border^ coveringBorder = nullptr;
        xaml_controls::ToolTip^ tip = nullptr;
        ToolTipEvents tipEvents;

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Margin = xaml::Thickness{ 40, 80, 0, 0 };

            hostGrid = ref new xaml_controls::Grid();
            hostGrid->Width = 220;
            hostGrid->Height = 50;

            disabledButton = ref new xaml_controls::Button();
            disabledButton->Content = L"Occluded Disabled";
            disabledButton->Width = 220;
            disabledButton->Height = 50;
            disabledButton->IsEnabled = false;

            tip = ref new xaml_controls::ToolTip();
            tip->Content = L"Disabled tip";
            xaml_controls::ToolTipService::SetToolTip(disabledButton, tip);
            xaml_controls::ToolTipService::SetInitialShowDelay(disabledButton, 80);
            xaml_controls::ToolTipService::SetShowDuration(disabledButton, 300);
            xaml_controls::ToolTipService::SetBetweenShowDelay(disabledButton, 0);
            xaml_controls::ToolTipService::SetShowOnDisabled(disabledButton, true);

            // Toggle ShowOnDisabled off/on repeatedly to exercise Loaded token revocation.
            for (int i = 0; i < 4; ++i)
            {
                xaml_controls::ToolTipService::SetShowOnDisabled(disabledButton, false);
                xaml_controls::ToolTipService::SetShowOnDisabled(disabledButton, true);
            }

            coveringBorder = ref new xaml_controls::Border();
            coveringBorder->Width = 220;
            coveringBorder->Height = 50;
            coveringBorder->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::LightGray);

            hostGrid->Children->Append(disabledButton);
            hostGrid->Children->Append(coveringBorder);
            root->Children->Append(hostGrid);
            TestServices::WindowHelper->WindowContent = root;
        });

        tipEvents.Attach(tip);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));

        LOG_OUTPUT(L"Covering Border without a tooltip occludes the disabled button behind it.");
        TestServices::InputHelper->MoveMouse(coveringBorder);
        VERIFY_IS_FALSE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(500)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());

        LOG_OUTPUT(L"Hiding the covering Border allows the disabled button tooltip to open and auto-close via ShowDuration.");
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        RunOnUIThread([&]() { coveringBorder->Visibility = xaml::Visibility::Collapsed; });
        TestServices::WindowHelper->WaitForIdle();

        tipEvents.opened->Reset();
        tipEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(disabledButton);
        VERIFY_IS_TRUE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1000)));
        VERIFY_IS_TRUE(tipEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1200)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"Moving away and returning after ShowDuration auto-close must reopen the disabled button's tooltip.");
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        Sleep(150);
        tipEvents.opened->Reset();
        tipEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(disabledButton);
        VERIFY_IS_TRUE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1000)));

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        VERIFY_IS_TRUE(tipEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1200)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"Toggling IsEnabled between true and false with ShowOnDisabled=True transitions cleanly.");
        RunOnUIThread([&]() { disabledButton->IsEnabled = true; });
        TestServices::WindowHelper->WaitForIdle();
        tipEvents.opened->Reset();
        tipEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(disabledButton);
        VERIFY_IS_TRUE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1000)));
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        VERIFY_IS_TRUE(tipEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1200)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        RunOnUIThread([&]() { disabledButton->IsEnabled = false; });
        TestServices::WindowHelper->WaitForIdle();
        tipEvents.opened->Reset();
        tipEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(disabledButton);
        VERIFY_IS_TRUE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1000)));
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        VERIFY_IS_TRUE(tipEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1200)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
    }

    void ToolTipServiceCoverageIntegrationTests::VerifyShowDurationExpiryInSafeZoneAllowsReopenOnNextHover()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Button^ target = nullptr;
        xaml_controls::ToolTip^ tip = nullptr;
        ToolTipEvents tipEvents;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            root->Margin = xaml::Thickness{ 80, 100, 0, 0 };

            target = ref new xaml_controls::Button();
            target->Content = L"SafeZone Target";
            target->Width = 160;
            target->Height = 40;

            tip = ref new xaml_controls::ToolTip();
            tip->Content = L"SafeZone tip";
            tip->Width = 160;
            tip->Height = 40;
            xaml_controls::ToolTipService::SetToolTip(target, tip);
            xaml_controls::ToolTipService::SetPlacement(target, PlacementMode::Bottom);
            xaml_controls::ToolTipService::SetInitialShowDelay(target, 80);
            xaml_controls::ToolTipService::SetShowDuration(target, 700);
            xaml_controls::ToolTipService::SetBetweenShowDelay(target, 0);

            root->Children->Append(target);
            TestServices::WindowHelper->WindowContent = root;
        });

        tipEvents.Attach(tip);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Hover target to open tooltip, move pointer onto tooltip (in safe zone, off owner), and let ShowDuration expire.");
        tipEvents.opened->Reset();
        tipEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(target);
        tipEvents.opened->WaitForDefault();

        // Move pointer onto the open tooltip itself (off the owner, inside the safe zone).
        TestServices::InputHelper->MoveMouse(tip);
        VERIFY_IS_TRUE(tipEvents.closed->WaitForNoThrow(std::chrono::milliseconds(2000)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());

        LOG_OUTPUT(L"Hovering the same owner again after safe-zone ShowDuration expiry must reopen the tooltip.");
        tipEvents.opened->Reset();
        tipEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(target);
        tipEvents.opened->WaitForDefault();

        LOG_OUTPUT(L"When ShowDuration expires with the pointer still over the owner, it must not immediately reopen.");
        VERIFY_IS_TRUE(tipEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1800)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
        tipEvents.opened->Reset();
        VERIFY_IS_FALSE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(500)));
        VERIFY_ARE_EQUAL(0u, OpenPopupCount());

        LOG_OUTPUT(L"Moving off the owner and returning reopens the tooltip.");
        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        TestServices::WindowHelper->WaitForIdle();
        tipEvents.opened->Reset();
        tipEvents.closed->Reset();
        TestServices::InputHelper->MoveMouse(target);
        VERIFY_IS_TRUE(tipEvents.opened->WaitForNoThrow(std::chrono::milliseconds(1000)));

        TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
        VERIFY_IS_TRUE(tipEvents.closed->WaitForNoThrow(std::chrono::milliseconds(1200)));
        VERIFY_ARE_EQUAL(0u, WaitForNoOpenPopup());
    }
#endif // MUX_PRERELEASE

} } } } } }
