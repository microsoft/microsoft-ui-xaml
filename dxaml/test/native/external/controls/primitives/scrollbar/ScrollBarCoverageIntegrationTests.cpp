// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollBarCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <TestCleanupWrapper.h>
#include <ControlHelper.h>

#undef GetClassName // Conflicts with automation peer method of the same name

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

#define XAML_NAMESPACES L"xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace ScrollBar {

    namespace
    {
        // Scroll events raised by a ScrollBar, shared with the handler through a shared_ptr.
        struct ScrollLog
        {
            std::vector<xaml_primitives::ScrollEventType> types;
        };


        // Loads a Grid holding a horizontal and a vertical ScrollBar (MouseIndicator mode) and a plain Border.
        xaml::FrameworkElement^ LoadScrollBars()
        {
            xaml::FrameworkElement^ root = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
            TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));
            RunOnUIThread([&]()
            {
                try
                {
                    root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(
                        L"<Grid " XAML_NAMESPACES L" Width='500' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Transparent'>"
                        L"  <ScrollBar x:Name='horizontal' Orientation='Horizontal' IndicatorMode='MouseIndicator' Width='400' HorizontalAlignment='Left' VerticalAlignment='Top'"
                        L"             Minimum='0' Maximum='100' ViewportSize='20' LargeChange='10' SmallChange='1' Margin='20,20,0,0'/>"
                        L"  <ScrollBar x:Name='vertical' Orientation='Vertical' IndicatorMode='MouseIndicator' Height='300' HorizontalAlignment='Right' VerticalAlignment='Top'"
                        L"             Minimum='0' Maximum='100' ViewportSize='20' Margin='0,60,20,0'/>"
                        L"  <Border x:Name='plain' Width='60' Height='60' Background='Gray' HorizontalAlignment='Left' VerticalAlignment='Bottom' Margin='20,0,0,20'/>"
                        L"</Grid>"));
                    loadedRegistration.Attach(root, [loadedEvent]() { loadedEvent->Set(); });
                    TestServices::WindowHelper->WindowContent = root;
                }
                catch (Platform::Exception^ e)
                {
                    // A load failure must fail the test (the Loaded wait times out), not escape the UI-thread callback.
                    LOG_OUTPUT(L"Loading the test content failed: 0x%08x", e->HResult);
                }
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            return root;
        }
    }

    bool ScrollBarCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollBarCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ScrollBarCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollBarCoverageIntegrationTests::ReappliedTemplateUsesNewPartsAndHorizontalThumbDrags()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadScrollBars();
        xaml_primitives::ScrollBar^ scrollBar = nullptr;
        xaml_primitives::Thumb^ oldThumb = nullptr;
        xaml_primitives::Thumb^ thumb = nullptr;
        xaml_primitives::RepeatButton^ largeIncrease = nullptr;
        auto log = std::make_shared<ScrollLog>();

        RunOnUIThread([&]()
        {
            scrollBar = safe_cast<xaml_primitives::ScrollBar^>(root->FindName(L"horizontal"));
            oldThumb = dynamic_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(scrollBar, L"HorizontalThumb"));
            VERIFY_IS_NOT_NULL(oldThumb);

            // Remove the template and apply it again: the ScrollBar switches to the new template parts.
            auto scrollBarTemplate = scrollBar->Template;
            scrollBar->Template = nullptr;
            scrollBar->UpdateLayout();
            scrollBar->Template = scrollBarTemplate;
            scrollBar->UpdateLayout();
            thumb = dynamic_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(scrollBar, L"HorizontalThumb"));
            largeIncrease = dynamic_cast<xaml_primitives::RepeatButton^>(TreeHelper::GetVisualChildByName(scrollBar, L"HorizontalLargeIncrease"));
            VERIFY_IS_NOT_NULL(thumb);
            VERIFY_IS_NOT_NULL(largeIncrease);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(oldThumb, thumb));

            scrollBar->Scroll += ref new xaml_primitives::ScrollEventHandler([log](Platform::Object^, xaml_primitives::ScrollEventArgs^ args)
            {
                log->types.push_back(args->ScrollEventType);
            });
        });
        TestServices::WindowHelper->WaitForIdle();
        if (!thumb || !largeIncrease)
        {
            return;
        }

        // One click on the large-increase area scrolls by exactly one LargeChange.
        TestServices::InputHelper->MoveMouse(scrollBar);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(largeIncrease);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            const auto largeIncrements = std::count(log->types.begin(), log->types.end(), xaml_primitives::ScrollEventType::LargeIncrement);
            LOG_OUTPUT(L"Value after the click: %f (%d LargeIncrement events)", scrollBar->Value, static_cast<int>(largeIncrements));
            VERIFY_ARE_EQUAL(1, static_cast<int>(largeIncrements));
            VERIFY_ARE_EQUAL(10.0, scrollBar->Value);
            log->types.clear();
        });

        // Drag the thumb 60px to the right; the button is always released.
        // Contract: the value moves by the drag distance scaled from the free track length
        // (ScrollBar length - small repeat buttons - thumb) to the Minimum..Maximum range.
        const double dragDistance = 60.0;
        wf::Point start{};
        double freeTrackLength = 0.0;
        RunOnUIThread([&]()
        {
            start = thumb->TransformToVisual(nullptr)->TransformPoint(wf::Point(static_cast<float>(thumb->ActualWidth / 2), static_cast<float>(thumb->ActualHeight / 2)));
            double repeatButtons = 0.0;
            for (auto name : { L"HorizontalSmallDecrease", L"HorizontalSmallIncrease" })
            {
                auto button = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(scrollBar, ref new Platform::String(name)));
                if (button)
                {
                    repeatButtons += button->ActualWidth + button->Margin.Left + button->Margin.Right;
                }
            }
            freeTrackLength = scrollBar->ActualWidth - repeatButtons - thumb->ActualWidth;
            LOG_OUTPUT(L"ScrollBar %f, repeat buttons %f, thumb %f, free track %f", scrollBar->ActualWidth, repeatButtons, thumb->ActualWidth, freeTrackLength);
        });
        VERIFY_IS_GREATER_THAN(freeTrackLength, dragDistance);
        if (freeTrackLength <= dragDistance)
        {
            return;
        }
        const wf::Point end(start.X + static_cast<float>(dragDistance), start.Y);
        TestServices::InputHelper->MouseButtonDown(start, test_infra::MouseButton::Left);
        {
            auto release = wil::scope_exit([&]()
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(end, test_infra::MouseButton::Left);
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Failed to release the mouse button.");
                }
            });
            TestServices::InputHelper->MoveMouse(wf::Point(start.X + 30, start.Y));
            TestServices::InputHelper->MoveMouse(end);
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const double range = scrollBar->Maximum - scrollBar->Minimum;
            const double expected = (std::min)(scrollBar->Maximum, 10.0 + dragDistance / freeTrackLength * range);
            // Injected input lands on whole pixels: allow up to 2px of drag error.
            const double tolerance = 2.0 / freeTrackLength * range;
            LOG_OUTPUT(L"Value after the drag: %f, expected %f +/- %f (%d scroll events)", scrollBar->Value, expected, tolerance, static_cast<int>(log->types.size()));
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(scrollBar->Value - expected), tolerance);
            VERIFY_IS_LESS_THAN_OR_EQUAL(scrollBar->Value, scrollBar->Maximum);
            VERIFY_IS_TRUE(std::find(log->types.begin(), log->types.end(), xaml_primitives::ScrollEventType::ThumbTrack) != log->types.end());
            VERIFY_IS_TRUE(std::find(log->types.begin(), log->types.end(), xaml_primitives::ScrollEventType::EndScroll) != log->types.end());
        });
    }

    void ScrollBarCoverageIntegrationTests::DoubleTapIsHandledAndPeerReportsOrientation()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadScrollBars();
        xaml_primitives::ScrollBar^ horizontal = nullptr;
        xaml::FrameworkElement^ plain = nullptr;

        struct TapLog
        {
            std::vector<std::pair<Platform::Object^, bool>> doubleTaps; // (original source, handled)
        };
        auto tapLog = std::make_shared<TapLog>();
        xaml_input::DoubleTappedEventHandler^ handler = nullptr;

        RunOnUIThread([&]()
        {
            horizontal = safe_cast<xaml_primitives::ScrollBar^>(root->FindName(L"horizontal"));
            auto vertical = safe_cast<xaml_primitives::ScrollBar^>(root->FindName(L"vertical"));
            plain = safe_cast<xaml::FrameworkElement^>(root->FindName(L"plain"));

            auto horizontalPeer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(horizontal);
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_automation_peers::ScrollBarAutomationPeer^>(horizontalPeer));
            VERIFY_IS_TRUE(horizontalPeer->GetOrientation() == xaml_automation_peers::AutomationOrientation::Horizontal);
            auto verticalPeer = ref new xaml_automation_peers::ScrollBarAutomationPeer(vertical);
            VERIFY_ARE_EQUAL(Platform::StringReference(L"Microsoft.UI.Xaml.Automation.Peers.ScrollBarAutomationPeer"), verticalPeer->GetType()->FullName);
            VERIFY_IS_TRUE(verticalPeer->GetOrientation() == xaml_automation_peers::AutomationOrientation::Vertical);

            // Identifiers address the typed properties; switching Orientation is reflected by the peer.
            vertical->SetValue(xaml_primitives::ScrollBar::OrientationProperty, xaml_controls::Orientation::Horizontal);
            VERIFY_IS_TRUE(vertical->Orientation == xaml_controls::Orientation::Horizontal);
            VERIFY_IS_TRUE(verticalPeer->GetOrientation() == xaml_automation_peers::AutomationOrientation::Horizontal);
            vertical->Orientation = xaml_controls::Orientation::Vertical;
            VERIFY_IS_TRUE(safe_cast<xaml_controls::Orientation>(vertical->GetValue(xaml_primitives::ScrollBar::OrientationProperty)) == xaml_controls::Orientation::Vertical);
            vertical->SetValue(xaml_primitives::ScrollBar::ViewportSizeProperty, 35.0);
            VERIFY_ARE_EQUAL(35.0, vertical->ViewportSize);
            VERIFY_ARE_EQUAL(20.0, safe_cast<double>(horizontal->GetValue(xaml_primitives::ScrollBar::ViewportSizeProperty)));

            handler = ref new xaml_input::DoubleTappedEventHandler([tapLog](Platform::Object^, xaml_input::DoubleTappedRoutedEventArgs^ args)
            {
                tapLog->doubleTaps.emplace_back(args->OriginalSource, args->Handled);
            });
            root->AddHandler(xaml::UIElement::DoubleTappedEvent, handler, true /*handledEventsToo*/);
        });

        // Double-click the plain Border (control: not handled), then the ScrollBar.
        TestServices::InputHelper->LeftMouseClick(plain);
        TestServices::InputHelper->LeftMouseClick(plain);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->MoveMouse(horizontal);
        TestServices::WindowHelper->WaitForIdle();
        TestServices::InputHelper->LeftMouseClick(horizontal);
        TestServices::InputHelper->LeftMouseClick(horizontal);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            root->RemoveHandler(xaml::UIElement::DoubleTappedEvent, handler);
            LOG_OUTPUT(L"DoubleTapped events seen by the root: %d", static_cast<int>(tapLog->doubleTaps.size()));
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(tapLog->doubleTaps.size()));
            if (tapLog->doubleTaps.size() == 2)
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(plain, tapLog->doubleTaps[0].first));
                VERIFY_IS_FALSE(tapLog->doubleTaps[0].second);
                // The second double tap came from inside the ScrollBar and was marked handled by it.
                bool insideScrollBar = false;
                for (auto node = dynamic_cast<xaml::DependencyObject^>(tapLog->doubleTaps[1].first); node; node = xaml_media::VisualTreeHelper::GetParent(node))
                {
                    insideScrollBar = insideScrollBar || ControlHelper::AreSameObject(node, horizontal);
                }
                VERIFY_IS_TRUE(insideScrollBar);
                VERIFY_IS_TRUE(tapLog->doubleTaps[1].second);
            }
        });
    }

} } } } } } }
