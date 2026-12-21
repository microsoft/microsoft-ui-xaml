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
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <roapi.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#include <windows.ui.viewmanagement.h>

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

        // ABI::Windows::UI::ViewManagement::IUISettings5 (UniversalApiContract 8), which this project's contract version
        // does not declare; only the first method is used.
        struct __declspec(uuid("5349d588-0cb5-5f05-bd34-706b3231f0bd")) __declspec(novtable) IUISettings5AutoHide : public IInspectable
        {
            virtual HRESULT STDMETHODCALLTYPE get_AutoHideScrollBars(boolean* value) = 0;
        };

        // The setting ScrollBar reads to start in NoIndicator: UISettings.AutoHideScrollBars, or the DynamicScrollbars
        // registry value (default on) where IUISettings5 is not available.
        bool AreScrollBarsAutoHidden()
        {
            ::Microsoft::WRL::ComPtr<IInspectable> inspectable;
            VERIFY_SUCCEEDED(::RoActivateInstance(::Microsoft::WRL::Wrappers::HStringReference(RuntimeClass_Windows_UI_ViewManagement_UISettings).Get(), &inspectable));
            ::Microsoft::WRL::ComPtr<IUISettings5AutoHide> settings5;
            if (inspectable && SUCCEEDED(inspectable.As(&settings5)))
            {
                boolean autoHide = TRUE;
                VERIFY_SUCCEEDED(settings5->get_AutoHideScrollBars(&autoHide));
                return !!autoHide;
            }
            DWORD value = 0;
            DWORD size = sizeof(value);
            return ::RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Accessibility", L"DynamicScrollbars", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS || value != 0;
        }
    }

    // Counts the NoIndicator requests that reach a custom visual state manager.
    ref class NoIndicatorCountingVsm sealed : public xaml::VisualStateManager
    {
    public:
        int GetNoIndicatorCount()
        {
            return noIndicatorCount;
        }

        bool GoToStateCore(
            xaml_controls::Control^ control,
            xaml::FrameworkElement^ templateRoot,
            Platform::String^ stateName,
            xaml::VisualStateGroup^ group,
            xaml::VisualState^ state,
            bool useTransitions
        ) override
        {
            if (stateName == L"NoIndicator")
            {
                noIndicatorCount++;
            }

            return xaml::VisualStateManager::GoToStateCore(
                control, templateRoot, stateName, group, state, useTransitions);
        }

    private:
        int noIndicatorCount{ 0 };
    };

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

    void ScrollBarCoverageIntegrationTests::DetachedOldThumbNoLongerDrivesScrollBar()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadScrollBars();
        xaml_primitives::ScrollBar^ scrollBar = nullptr;
        xaml_primitives::Thumb^ oldThumb = nullptr;
        double valueBefore = -1.0;

        struct DragLog
        {
            int oldThumbDeltas = 0;
            std::vector<xaml_primitives::ScrollEventType> scrolls;
        };
        auto log = std::make_shared<DragLog>();

        RunOnUIThread([&]()
        {
            try
            {
                scrollBar = safe_cast<xaml_primitives::ScrollBar^>(root->FindName(L"horizontal"));
                auto thumb = dynamic_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(scrollBar, L"HorizontalThumb"));
                VERIFY_IS_NOT_NULL(thumb);
                if (!thumb)
                {
                    return;
                }

                // Re-template the ScrollBar; its old thumb is released from the template.
                auto scrollBarTemplate = scrollBar->Template;
                scrollBar->Template = nullptr;
                scrollBar->UpdateLayout();
                scrollBar->Template = scrollBarTemplate;
                scrollBar->UpdateLayout();
                auto newThumb = dynamic_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(scrollBar, L"HorizontalThumb"));
                VERIFY_IS_NOT_NULL(newThumb);
                VERIFY_IS_FALSE(ControlHelper::AreSameObject(thumb, newThumb));

                // Move the old thumb out of the discarded template (if it is still attached to it) into a visible,
                // hit-testable host.
                auto oldParent = dynamic_cast<xaml_controls::Panel^>(xaml_media::VisualTreeHelper::GetParent(thumb));
                unsigned int index = 0;
                if (oldParent && oldParent->Children->IndexOf(thumb, &index))
                {
                    oldParent->Children->RemoveAt(index);
                }
                VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(thumb));

                auto host = ref new xaml_controls::Canvas();
                host->Width = 300;
                host->Height = 40;
                host->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                host->VerticalAlignment = xaml::VerticalAlignment::Top;
                host->Margin = xaml::ThicknessHelper::FromLengths(100, 200, 0, 0);
                host->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Transparent);
                thumb->Width = 60;
                thumb->Height = 24;
                thumb->Opacity = 1.0;
                thumb->RenderTransform = nullptr;
                thumb->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
                xaml_controls::Canvas::SetTop(thumb, 8);
                host->Children->Append(thumb);
                safe_cast<xaml_controls::Panel^>(root)->Children->Append(host);
                oldThumb = thumb;

                // Positive control: the old thumb still raises its own DragDelta when dragged.
                oldThumb->DragDelta += ref new xaml_primitives::DragDeltaEventHandler([log](Platform::Object^, xaml_primitives::DragDeltaEventArgs^)
                {
                    ++log->oldThumbDeltas;
                });
                scrollBar->Scroll += ref new xaml_primitives::ScrollEventHandler([log](Platform::Object^, xaml_primitives::ScrollEventArgs^ args)
                {
                    log->scrolls.push_back(args->ScrollEventType);
                });
                valueBefore = scrollBar->Value;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Moving the old thumb failed: 0x%08x", e->HResult);
                oldThumb = nullptr;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(oldThumb);
        if (!oldThumb)
        {
            return;
        }

        wf::Point start{};
        RunOnUIThread([&]()
        {
            start = oldThumb->TransformToVisual(nullptr)->TransformPoint(wf::Point(static_cast<float>(oldThumb->ActualWidth / 2), static_cast<float>(oldThumb->ActualHeight / 2)));
        });
        const wf::Point end(start.X + 60, start.Y);
        TestServices::InputHelper->MoveMouse(start);
        TestServices::WindowHelper->WaitForIdle();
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
            LOG_OUTPUT(L"Old thumb DragDelta events: %d; ScrollBar Value %f -> %f; Scroll events: %d",
                log->oldThumbDeltas, valueBefore, scrollBar->Value, static_cast<int>(log->scrolls.size()));
            VERIFY_IS_GREATER_THAN(log->oldThumbDeltas, 0);
            VERIFY_ARE_EQUAL(valueBefore, scrollBar->Value);
            VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(log->scrolls.size()));
        });
    }

    void ScrollBarCoverageIntegrationTests::ProgrammaticScrollDuringThumbDragShiftsTheDrag()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        auto loadedEvent = std::make_shared<Event>();
        auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));
        RunOnUIThread([&]()
        {
            try
            {
                auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(
                    L"<Grid " XAML_NAMESPACES L" Width='500' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top' Background='Transparent'>"
                    L"  <ScrollViewer x:Name='scrollViewer' Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'"
                    L"                VerticalScrollBarVisibility='Visible' VerticalScrollMode='Enabled' HorizontalScrollBarVisibility='Disabled' ZoomMode='Disabled'>"
                    L"    <Border Height='3000' Background='Gray'/>"
                    L"  </ScrollViewer>"
                    L"</Grid>"));
                scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(root->FindName(L"scrollViewer"));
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

        // Moving the mouse over the ScrollViewer shows its mouse indicators (the full ScrollBar with a draggable thumb).
        TestServices::InputHelper->MoveMouse(scrollViewer);
        TestServices::WindowHelper->WaitForIdle();

        xaml_primitives::ScrollBar^ scrollBar = nullptr;
        xaml_primitives::Thumb^ thumb = nullptr;
        double scale = 0.0;
        wf::Point start{};
        RunOnUIThread([&]()
        {
            scrollBar = dynamic_cast<xaml_primitives::ScrollBar^>(TreeHelper::GetVisualChildByName(scrollViewer, L"VerticalScrollBar"));
            VERIFY_IS_NOT_NULL(scrollBar);
            thumb = scrollBar ? dynamic_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalThumb")) : nullptr;
            VERIFY_IS_NOT_NULL(thumb);
            if (!thumb)
            {
                return;
            }
            double repeatButtons = 0.0;
            for (auto name : { L"VerticalSmallDecrease", L"VerticalSmallIncrease" })
            {
                auto button = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(scrollBar, ref new Platform::String(name)));
                if (button)
                {
                    repeatButtons += button->ActualHeight + button->Margin.Top + button->Margin.Bottom;
                }
            }
            const double freeTrack = scrollBar->ActualHeight - repeatButtons - thumb->ActualHeight;
            // Contract of a thumb drag: one pixel of drag moves the value by range / free track length.
            scale = freeTrack > 0 ? (scrollBar->Maximum - scrollBar->Minimum) / freeTrack : 0.0;
            start = thumb->TransformToVisual(nullptr)->TransformPoint(wf::Point(static_cast<float>(thumb->ActualWidth / 2), static_cast<float>(thumb->ActualHeight / 2)));
            LOG_OUTPUT(L"ScrollBar %f high, repeat buttons %f, thumb %f, range %f, scale %f, indicator mode %d",
                scrollBar->ActualHeight, repeatButtons, thumb->ActualHeight, scrollBar->Maximum - scrollBar->Minimum, scale, static_cast<int>(scrollBar->IndicatorMode));
            VERIFY_ARE_EQUAL(0.0, scrollViewer->VerticalOffset);
        });
        VERIFY_IS_GREATER_THAN(scale, 0.0);
        if (!thumb || scale <= 0.0)
        {
            return;
        }

        const float firstDrag = 20.0f;
        const float secondDrag = 20.0f;
        const double programmaticOffset = 1000.0;
        double offsetDuringDrag = -1.0;
        double offsetAfterChangeView = -1.0;
        const wf::Point end(start.X, start.Y + firstDrag + secondDrag);
        TestServices::InputHelper->MoveMouse(start);
        TestServices::WindowHelper->WaitForIdle();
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
            TestServices::InputHelper->MoveMouse(wf::Point(start.X, start.Y + firstDrag / 2));
            TestServices::InputHelper->MoveMouse(wf::Point(start.X, start.Y + firstDrag));
            TestServices::WindowHelper->WaitForIdle();

            // A programmatic scroll arrives while the thumb is still being dragged.
            RunOnUIThread([&]()
            {
                offsetDuringDrag = scrollViewer->VerticalOffset;
                scrollViewer->ChangeView(nullptr, programmaticOffset, nullptr, true /*disableAnimation*/);
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { offsetAfterChangeView = scrollViewer->VerticalOffset; });

            TestServices::InputHelper->MoveMouse(wf::Point(start.X, start.Y + firstDrag + secondDrag / 2));
            TestServices::InputHelper->MoveMouse(end);
            TestServices::WindowHelper->WaitForIdle();
        }
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Injected input lands on whole pixels: allow 2px of drag error.
            const double tolerance = 2.0 * scale;
            LOG_OUTPUT(L"Offsets: during drag %f (expected %f), after ChangeView %f, final %f (expected %f +/- %f)",
                offsetDuringDrag, firstDrag * scale, offsetAfterChangeView, scrollViewer->VerticalOffset, programmaticOffset + secondDrag * scale, tolerance);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(offsetDuringDrag - firstDrag * scale), tolerance);
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(offsetAfterChangeView - programmaticOffset), 1.0);
            // The rest of the drag continues from the programmatic offset instead of jumping back to the dragged position.
            VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(scrollViewer->VerticalOffset - (programmaticOffset + secondDrag * scale)), tolerance);
        });
    }

    void ScrollBarCoverageIntegrationTests::LayoutCycleThroughScrollBarSizeFailsUpdateLayoutAndRecovers()
    {
        TestCleanupWrapper cleanup;
        auto root = LoadScrollBars();
        struct CycleLog
        {
            int sizeChanges = 0;
            bool toggle = true;
        };
        auto log = std::make_shared<CycleLog>();
        HRESULT hr = S_OK;
        double finalWidth = 0.0;

        RunOnUIThread([&]()
        {
            auto scrollBar = safe_cast<xaml_primitives::ScrollBar^>(root->FindName(L"horizontal"));
            // Every size change of the ScrollBar changes its width again: layout never settles.
            auto token = scrollBar->SizeChanged += ref new xaml::SizeChangedEventHandler([log, scrollBar](Platform::Object^, xaml::SizeChangedEventArgs^)
            {
                ++log->sizeChanges;
                if (log->toggle)
                {
                    scrollBar->Width = (scrollBar->Width == 400.0) ? 401.0 : 400.0;
                }
            });
            try
            {
                DisableErrorReportingScopeGuard errorGuard;
                scrollBar->Width = 401.0;
                root->UpdateLayout();
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }

            // Once the handler stops resizing, layout settles at the last requested width. 352 is a multiple of 4, so layout
            // rounding keeps it exact at fractional scale factors (125%, 150%, 175%).
            log->toggle = false;
            scrollBar->SizeChanged -= token;
            scrollBar->Width = 352.0;
            try
            {
                root->UpdateLayout();
                finalWidth = scrollBar->ActualWidth;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"UpdateLayout after removing the cycle failed: 0x%08x", e->HResult);
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"UpdateLayout result 0x%08x after %d size changes; final width %f", hr, log->sizeChanges, finalWidth);
        // UIElement.UpdateLayout returns the core layout error without mapping it to the documented E_LAYOUTCYCLE (0x802B0014):
        // in this host the cycle surfaces as AG_E_LAYOUT_CYCLE (0x88000FA8, observed on the VM). Accept either code so the test
        // checks that a layout cycle is reported, not which of the two equivalent codes the projection uses.
        VERIFY_IS_TRUE(hr == static_cast<HRESULT>(0x802B0014) || hr == static_cast<HRESULT>(0x88000FA8));
        VERIFY_IS_GREATER_THAN(log->sizeChanges, 2);
        VERIFY_ARE_EQUAL(352.0, finalWidth);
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

    void ScrollBarCoverageIntegrationTests::AutoHiddenIndicatorRootsCollapseOnFirstFrame()
    {
        // ScrollBar applies its template in NoIndicator only when scroll bars auto-hide.
        if (!AreScrollBarsAutoHidden())
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Windows 'Always show scrollbars' is enabled (UISettings.AutoHideScrollBars is false); a ScrollBar starts in MouseIndicator.");
            return;
        }

        bool perfOptIn = true;
        {
            WEX::Common::String value;
            if (SUCCEEDED(WEX::TestExecution::TestData::TryGetValue(L"PerfOptIn", value)))
            {
                perfOptIn = (value.CompareNoCase(L"true") == 0);
            }
        }

        TestCleanupWrapper cleanup;
        // Destroyed first, so the callback is removed before the default cleanup resets the content.
        TestCleanupWrapper postTickCleanup([]()
        {
            TestServices::WindowHelper->SetPostTickCallback(nullptr);
        });

        struct FirstFrame
        {
            bool recorded = false;
            xaml::Visibility verticalRoot = xaml::Visibility::Visible;
            xaml::Visibility verticalPanningRoot = xaml::Visibility::Visible;
        };
        auto firstFrame = std::make_shared<FirstFrame>();
        auto recordedEvent = std::make_shared<Event>();
        xaml_primitives::ScrollBar^ scrollBar = nullptr;

        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));
        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(
                L"<Grid " XAML_NAMESPACES L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ScrollBar x:Name='vertical' Orientation='Vertical' Height='300' HorizontalAlignment='Right' VerticalAlignment='Top'"
                L"             Minimum='0' Maximum='100' ViewportSize='20'/>"
                L"</Grid>"));
            scrollBar = safe_cast<xaml_primitives::ScrollBar^>(root->FindName(L"vertical"));
            auto target = scrollBar;

            // Runs after each frame is rendered. The first frame that finds the template parts is the one in which the
            // ScrollBar applied its template and started its NoIndicator storyboard.
            TestServices::WindowHelper->SetPostTickCallback(ref new PostTickCallback([firstFrame, recordedEvent, target]()
            {
                if (firstFrame->recorded)
                {
                    return;
                }
                auto verticalRoot = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(target, L"VerticalRoot"));
                auto verticalPanningRoot = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(target, L"VerticalPanningRoot"));
                if (verticalRoot && verticalPanningRoot)
                {
                    firstFrame->verticalRoot = verticalRoot->Visibility;
                    firstFrame->verticalPanningRoot = verticalPanningRoot->Visibility;
                    firstFrame->recorded = true;
                    recordedEvent->Set();
                }
            }));

            TestServices::WindowHelper->WindowContent = root;
        });
        recordedEvent->WaitForDefault();
        TestServices::WindowHelper->SetPostTickCallback(nullptr);
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"PerfOptIn %s, first frame: VerticalRoot %d, VerticalPanningRoot %d",
            perfOptIn ? L"on" : L"off", static_cast<int>(firstFrame->verticalRoot), static_cast<int>(firstFrame->verticalPanningRoot));
        VERIFY_IS_TRUE(firstFrame->recorded);
        // With PerfOptIn on, the transparent indicator parts are never in the rendered frame, so they are not rasterized.
        const xaml::Visibility expected = perfOptIn ? xaml::Visibility::Collapsed : xaml::Visibility::Visible;
        VERIFY_ARE_EQUAL(expected, firstFrame->verticalRoot);
        VERIFY_ARE_EQUAL(expected, firstFrame->verticalPanningRoot);

        RunOnUIThread([&]()
        {
            auto verticalRoot = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalRoot"));
            VERIFY_IS_NOT_NULL(verticalRoot);
            VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, verticalRoot->Visibility);
            scrollBar->IndicatorMode = xaml_primitives::ScrollingIndicatorMode::MouseIndicator;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto verticalRoot = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalRoot"));
            auto thumb = dynamic_cast<xaml_primitives::Thumb^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalThumb"));
            VERIFY_IS_NOT_NULL(verticalRoot);
            VERIFY_IS_NOT_NULL(thumb);
            if (verticalRoot && thumb)
            {
                LOG_OUTPUT(L"MouseIndicator: VerticalRoot %d, thumb opacity %f, thumb height %f",
                    static_cast<int>(verticalRoot->Visibility), thumb->Opacity, thumb->ActualHeight);
                VERIFY_ARE_EQUAL(xaml::Visibility::Visible, verticalRoot->Visibility);
                VERIFY_ARE_EQUAL(1.0, thumb->Opacity);
                VERIFY_IS_GREATER_THAN(thumb->ActualHeight, 0.0);
            }
            scrollBar->IndicatorMode = xaml_primitives::ScrollingIndicatorMode::TouchIndicator;
        });
        TestServices::WindowHelper->WaitForIdle();

        // The snapped NoIndicator storyboard collapsed the panning root too; leaving NoIndicator must restore it.
        RunOnUIThread([&]()
        {
            auto verticalPanningRoot = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalPanningRoot"));
            auto panningThumb = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalPanningThumb"));
            VERIFY_IS_NOT_NULL(verticalPanningRoot);
            VERIFY_IS_NOT_NULL(panningThumb);
            if (verticalPanningRoot && panningThumb)
            {
                LOG_OUTPUT(L"TouchIndicator: VerticalPanningRoot %d, opacity %f, panning thumb height %f",
                    static_cast<int>(verticalPanningRoot->Visibility), verticalPanningRoot->Opacity, panningThumb->ActualHeight);
                VERIFY_ARE_EQUAL(xaml::Visibility::Visible, verticalPanningRoot->Visibility);
                VERIFY_ARE_EQUAL(1.0, verticalPanningRoot->Opacity);
                VERIFY_IS_GREATER_THAN(panningThumb->ActualHeight, 0.0);
            }
            scrollBar->IndicatorMode = xaml_primitives::ScrollingIndicatorMode::None;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto verticalRoot = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalRoot"));
            auto verticalPanningRoot = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(scrollBar, L"VerticalPanningRoot"));
            VERIFY_IS_NOT_NULL(verticalRoot);
            VERIFY_IS_NOT_NULL(verticalPanningRoot);
            if (verticalRoot && verticalPanningRoot)
            {
                VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, verticalRoot->Visibility);
                VERIFY_ARE_EQUAL(xaml::Visibility::Collapsed, verticalPanningRoot->Visibility);
            }
        });
    }

    void ScrollBarCoverageIntegrationTests::CustomVisualStateManagerGetsSameRequestsWithPerfOptIn()
    {
        // ScrollBar requests NoIndicator while applying its template only when scroll bars auto-hide.
        if (!AreScrollBarsAutoHidden())
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Windows 'Always show scrollbars' is enabled (UISettings.AutoHideScrollBars is false); a ScrollBar starts in MouseIndicator.");
            return;
        }

        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));

        // Loads a ScrollBar whose template root uses a new counting visual state manager, and returns the number of
        // NoIndicator requests the manager got while the ScrollBar loaded.
        auto countNoIndicatorRequests = [](bool perfOptIn)
        {
            RuntimeEnabledFeatureOverride perfOptInOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForcePerfOptIn, perfOptIn);
            NoIndicatorCountingVsm^ vsm = nullptr;
            RunOnUIThread([&]()
            {
                vsm = ref new NoIndicatorCountingVsm();
                xaml::Application::Current->Resources->Insert(L"NoIndicatorCountingVsm", vsm);
                TestServices::WindowHelper->WindowContent = safe_cast<xaml::UIElement^>(xaml_markup::XamlReader::Load(
                    L"<Grid " XAML_NAMESPACES L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                    L"  <ScrollBar Orientation='Vertical' Width='20' Height='300' HorizontalAlignment='Right' VerticalAlignment='Top'"
                    L"             Minimum='0' Maximum='100' ViewportSize='20'>"
                    L"    <ScrollBar.Template>"
                    L"      <ControlTemplate TargetType='ScrollBar'>"
                    L"        <Grid VisualStateManager.CustomVisualStateManager='{StaticResource NoIndicatorCountingVsm}'>"
                    L"          <VisualStateManager.VisualStateGroups>"
                    L"            <VisualStateGroup x:Name='ScrollingIndicatorStates'>"
                    L"              <VisualState x:Name='TouchIndicator'/>"
                    L"              <VisualState x:Name='MouseIndicator'/>"
                    L"              <VisualState x:Name='NoIndicator'/>"
                    L"            </VisualStateGroup>"
                    L"          </VisualStateManager.VisualStateGroups>"
                    L"        </Grid>"
                    L"      </ControlTemplate>"
                    L"    </ScrollBar.Template>"
                    L"  </ScrollBar>"
                    L"</Grid>"));
            });
            TestServices::WindowHelper->WaitForIdle();

            int count = 0;
            RunOnUIThread([&]()
            {
                count = vsm->GetNoIndicatorCount();
                TestServices::WindowHelper->WindowContent = nullptr;
                xaml::Application::Current->Resources->Remove(L"NoIndicatorCountingVsm");
            });
            TestServices::WindowHelper->WaitForIdle();

            LOG_OUTPUT(L"PerfOptIn %s: %d NoIndicator requests", perfOptIn ? L"on" : L"off", count);
            return count;
        };

        const int requestsWithPerfOptInOff = countNoIndicatorRequests(false);
        const int requestsWithPerfOptInOn = countNoIndicatorRequests(true);

        // The ScrollBar starts in NoIndicator, so the manager gets at least that request.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(requestsWithPerfOptInOff, 1);
        VERIFY_ARE_EQUAL(requestsWithPerfOptInOff, requestsWithPerfOptInOn);
    }

    void ScrollBarCoverageIntegrationTests::CollapsedStateSettersApplyAfterLoadWithPerfOptIn()
    {
        // ScrollBar goes to NoIndicator and then to Collapsed while applying its template only when scroll bars auto-hide.
        if (!AreScrollBarsAutoHidden())
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"Windows 'Always show scrollbars' is enabled (UISettings.AutoHideScrollBars is false); a ScrollBar starts in MouseIndicator.");
            return;
        }

        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(500, 400));

        // NoIndicator sets the probe's width to 10 and Collapsed sets it to 20. Collapsed is entered last.
        const std::wstring noIndicatorState =
            L"<VisualState x:Name='NoIndicator'>"
            L"  <VisualState.Setters><Setter Target='Probe.Width' Value='10'/></VisualState.Setters>"
            L"  <Storyboard><DoubleAnimation Storyboard.TargetName='Probe' Storyboard.TargetProperty='Opacity' To='0' Duration='0:0:1'/></Storyboard>"
            L"</VisualState>";
        const std::wstring collapsedState =
            L"<VisualState x:Name='Collapsed'>"
            L"  <VisualState.Setters><Setter Target='Probe.Width' Value='20'/></VisualState.Setters>"
            L"</VisualState>";
        const std::wstring indicatorStates =
            L"<VisualState x:Name='TouchIndicator'/>"
            L"<VisualState x:Name='MouseIndicator'/>" + noIndicatorState;
        const std::wstring separateGroups =
            L"<VisualStateGroup x:Name='ScrollingIndicatorStates'>" + indicatorStates + L"</VisualStateGroup>"
            L"<VisualStateGroup x:Name='ConsciousStates'>" + collapsedState + L"</VisualStateGroup>";
        const std::wstring sameGroup =
            L"<VisualStateGroup x:Name='ScrollingIndicatorStates'>" + indicatorStates + collapsedState + L"</VisualStateGroup>";

        // Loads a ScrollBar whose template has the given visual state groups and returns the probe's width.
        auto probeWidthAfterLoad = [](const std::wstring& groups, bool perfOptIn)
        {
            RuntimeEnabledFeatureOverride perfOptInOverride(RuntimeFeatureBehavior::RuntimeEnabledFeature::ForcePerfOptIn, perfOptIn);
            const std::wstring xaml =
                L"<Grid " XAML_NAMESPACES L" Width='400' Height='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <ScrollBar x:Name='scrollBar' Orientation='Vertical' Width='20' Height='300' HorizontalAlignment='Right' VerticalAlignment='Top'"
                L"             Minimum='0' Maximum='100' ViewportSize='20'>"
                L"    <ScrollBar.Template>"
                L"      <ControlTemplate TargetType='ScrollBar'>"
                L"        <Grid>"
                L"          <VisualStateManager.VisualStateGroups>" + groups + L"</VisualStateManager.VisualStateGroups>"
                L"          <Rectangle x:Name='Probe' Width='5' Height='5' Fill='Red'/>"
                L"        </Grid>"
                L"      </ControlTemplate>"
                L"    </ScrollBar.Template>"
                L"  </ScrollBar>"
                L"</Grid>";

            xaml_primitives::ScrollBar^ scrollBar = nullptr;
            RunOnUIThread([&]()
            {
                auto root = safe_cast<xaml::FrameworkElement^>(xaml_markup::XamlReader::Load(ref new Platform::String(xaml.c_str())));
                scrollBar = safe_cast<xaml_primitives::ScrollBar^>(root->FindName(L"scrollBar"));
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();

            double width = 0.0;
            RunOnUIThread([&]()
            {
                auto probe = dynamic_cast<xaml::FrameworkElement^>(TreeHelper::GetVisualChildByName(scrollBar, L"Probe"));
                VERIFY_IS_NOT_NULL(probe);
                if (probe)
                {
                    width = probe->Width;
                }
                TestServices::WindowHelper->WindowContent = nullptr;
            });
            TestServices::WindowHelper->WaitForIdle();
            return width;
        };

        struct ProbeWidths
        {
            double perfOptInOff;
            double perfOptInOn;
        };
        std::vector<ProbeWidths> results;
        for (const bool collapsedInSameGroup : { false, true })
        {
            const std::wstring& groups = collapsedInSameGroup ? sameGroup : separateGroups;
            results.push_back({ probeWidthAfterLoad(groups, false), probeWidthAfterLoad(groups, true) });
            LOG_OUTPUT(L"Collapsed in %s: probe width %f with PerfOptIn off, %f with PerfOptIn on",
                collapsedInSameGroup ? L"the NoIndicator group" : L"its own group", results.back().perfOptInOff, results.back().perfOptInOn);
        }

        for (const auto& widths : results)
        {
            VERIFY_ARE_EQUAL(20.0, widths.perfOptInOff);
            VERIFY_ARE_EQUAL(20.0, widths.perfOptInOn);
        }
    }

} } } } } } }
