// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "LayoutCycleIntegrationTests.h"

#include <climits>
#include <DisableErrorReportingScopeGuard.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <XamlTailored.h>

#include <errorcontext.h>
#include <ErrorContextStructure.h>
#include <IXamlTestHooks-errors.h>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    namespace
    {
        // A layout pass that never converges makes UIElement.UpdateLayout fail with a layout cycle error. It may surface
        // either as the internal AG_E_LAYOUT_CYCLE code (0x88000FA8) or as the public E_LAYOUTCYCLE (0x802B0014) it maps to.
        const HRESULT c_agLayoutCycle = static_cast<HRESULT>(0x88000FA8);
        const HRESULT c_eLayoutCycle = static_cast<HRESULT>(0x802B0014);

        // A real cycle runs its handler many times before layout gives up.
        const int c_minimumCycleCalls = 10;

        bool IsLayoutCycleError(HRESULT hr)
        {
            if (hr == c_agLayoutCycle)
            {
                LOG_OUTPUT(L"Observed the internal layout cycle code AG_E_LAYOUT_CYCLE (0x88000FA8).");
                return true;
            }

            if (hr == c_eLayoutCycle)
            {
                LOG_OUTPUT(L"Observed the public layout cycle code E_LAYOUTCYCLE (0x802B0014).");
                return true;
            }

            LOG_OUTPUT(L"0x%08X is not a layout cycle error.", static_cast<unsigned int>(hr));
            return false;
        }

        // Calls UpdateLayout and returns the failure instead of letting an exception escape the UI callback.
        HRESULT TryUpdateLayout(xaml::UIElement^ element)
        {
            try
            {
                element->UpdateLayout();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }

            return S_OK;
        }

        // Shared with the event handlers through a shared_ptr so that a late event never touches the test stack.
        struct CycleState
        {
            bool armed = false;
            int toggleLimit = INT_MAX;
            int calls = 0;
            int toggles = 0;
            int secondaryCalls = 0;
            int unexpectedArgs = 0;
            xaml::FrameworkElement^ target = nullptr;
        };

        // Sets Application.DebugSettings.LayoutCycleTracingLevel for the scope of a test and restores it.
        class ScopedLayoutCycleTracingLevel
        {
        public:
            explicit ScopedLayoutCycleTracingLevel(xaml::LayoutCycleTracingLevel level)
            {
                RunOnUIThread([&]()
                {
                    m_debugSettings = xaml::Application::Current->DebugSettings;
                    m_oldLevel = m_debugSettings->LayoutCycleTracingLevel;
                    m_debugSettings->LayoutCycleTracingLevel = level;
                    VERIFY_ARE_EQUAL(level, m_debugSettings->LayoutCycleTracingLevel);
                });
            }

            ~ScopedLayoutCycleTracingLevel()
            {
                if (m_debugSettings != nullptr)
                {
                    // Must not throw from the destructor.
                    try
                    {
                        RunOnUIThread([&]()
                        {
                            m_debugSettings->LayoutCycleTracingLevel = m_oldLevel;
                            m_debugSettings = nullptr;
                        });
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Restoring LayoutCycleTracingLevel on the UI thread failed.");
                    }
                }
            }

            ScopedLayoutCycleTracingLevel(const ScopedLayoutCycleTracingLevel&) = delete;
            ScopedLayoutCycleTracingLevel& operator=(const ScopedLayoutCycleTracingLevel&) = delete;
            ScopedLayoutCycleTracingLevel(ScopedLayoutCycleTracingLevel&&) = delete;
            ScopedLayoutCycleTracingLevel& operator=(ScopedLayoutCycleTracingLevel&&) = delete;

        private:
            xaml::DebugSettings^ m_debugSettings = nullptr;
            xaml::LayoutCycleTracingLevel m_oldLevel = xaml::LayoutCycleTracingLevel::None;
        };

        // Grid > Border (content sized, top-left aligned) > Border (100x50).
        struct CycleTree
        {
            xaml_controls::Grid^ root = nullptr;
            xaml_controls::Border^ outer = nullptr;
            xaml_controls::Border^ inner = nullptr;
        };

        CycleTree CreateCycleTree()
        {
            CycleTree tree;

            tree.inner = ref new xaml_controls::Border();
            tree.inner->Width = 100;
            tree.inner->Height = 50;
            tree.inner->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);

            tree.outer = ref new xaml_controls::Border();
            tree.outer->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            tree.outer->VerticalAlignment = xaml::VerticalAlignment::Top;
            tree.outer->Child = tree.inner;

            tree.root = ref new xaml_controls::Grid();
            tree.root->UseLayoutRounding = false;
            tree.root->Children->Append(tree.outer);

            return tree;
        }

        double Toggle(double value, double first, double second)
        {
            return value == first ? second : first;
        }

        // The width that results from 'toggles' handler toggles after the 100 -> 110 trigger.
        double ExpectedToggledWidth(int toggles)
        {
            return (toggles % 2 == 0) ? 110.0 : 100.0;
        }

        // STOWED_EXCEPTION_INFORMATION_V2 nested type of a warning context ('XAMW').
        constexpr ULONG c_warningContextType = 'X' | ('A' << 8) | ('M' << 16) | (static_cast<ULONG>('W') << 24);

        // Makes a fail-fast happen with IXamlErrorTestHooks::SetRoFailFastMock installed, returns the number of warning
        // contexts it would have stowed and clears the stowed contexts.
        size_t CountStowedWarningContexts()
        {
            auto hooks = TestServices::WindowHelper->GetErrorHandlingTestHooks();
            auto nativeHooks = reinterpret_cast<::IXamlErrorTestHooks*>(hooks);
            auto calls = std::make_shared<int>(0);
            auto warnings = std::make_shared<size_t>(0);
            std::function<decltype(RoFailFastWithErrorContextInternal2)> mock =
                [calls, warnings](HRESULT, ULONG count, _In_reads_opt_(count) PSTOWED_EXCEPTION_INFORMATION_V2 stowed[])
                {
                    // A propagating failure can fail-fast again in outer frames; count the first call only.
                    if ((*calls)++ == 0)
                    {
                        for (ULONG i = 0; stowed && i < count; ++i)
                        {
                            if (stowed[i] && stowed[i]->NestedExceptionType == c_warningContextType)
                            {
                                ++*warnings;
                            }
                        }
                    }
                };
            nativeHooks->SetRoFailFastMock(&mock);
            // The hook has no getter; no mock (nullptr) is its state outside this helper.
            auto resetMock = wil::scope_exit([nativeHooks]()
            {
                try
                {
                    nativeHooks->SetRoFailFastMock(nullptr);
                }
                catch (...)
                {
                }
            });

            RunOnUIThread([nativeHooks]()
            {
                auto debugSettings = xaml::Application::Current->DebugSettings;
                const bool originalFailFastOnErrors = debugSettings->FailFastOnErrors;
                debugSettings->FailFastOnErrors = true;
                auto restore = wil::scope_exit([debugSettings, nativeHooks, originalFailFastOnErrors]()
                {
                    try
                    {
                        debugSettings->FailFastOnErrors = originalFailFastOnErrors;
                    }
                    catch (...)
                    {
                    }
                    try
                    {
                        nativeHooks->ClearStowedExceptions();
                    }
                    catch (...)
                    {
                    }
                });

                // GetChildrenCount fails for a non-UIElement; with FailFastOnErrors that failure fails fast (mocked).
                try
                {
                    xaml_media::VisualTreeHelper::GetChildrenCount(ref new xaml_media::SolidColorBrush());
                }
                catch (Platform::Exception^)
                {
                }
            });

            VERIFY_IS_GREATER_THAN_OR_EQUAL(*calls, 1);
            return *warnings;
        }
    }

    bool LayoutCycleIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool LayoutCycleIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool LayoutCycleIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void LayoutCycleIntegrationTests::VerifySizeChangedLayoutCycleFailsUpdateLayout()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        ScopedLayoutCycleTracingLevel tracing(xaml::LayoutCycleTracingLevel::Low);

        auto state = std::make_shared<CycleState>();
        xaml_controls::Border^ outer = nullptr;
        xaml_controls::Border^ inner = nullptr;
        auto innerSizeChanged = CreateSafeEventRegistration(xaml::FrameworkElement, SizeChanged);
        auto outerSizeChanged = CreateSafeEventRegistration(xaml::FrameworkElement, SizeChanged);

        RunOnUIThread([&]()
        {
            auto tree = CreateCycleTree();
            outer = tree.outer;
            inner = tree.inner;

            innerSizeChanged.Attach(inner, ref new xaml::SizeChangedEventHandler(
                [state](Platform::Object^ sender, xaml::SizeChangedEventArgs^ args)
                {
                    if (!state->armed)
                    {
                        return;
                    }

                    ++state->calls;

                    // The previous size reported for the element must be the other toggle value.
                    const double newWidth = args->NewSize.Width;
                    const double previousWidth = args->PreviousSize.Width;
                    if ((newWidth != 100.0 && newWidth != 110.0) || previousWidth != Toggle(newWidth, 100.0, 110.0))
                    {
                        ++state->unexpectedArgs;
                    }

                    if (state->toggles < state->toggleLimit)
                    {
                        ++state->toggles;
                        auto element = safe_cast<xaml::FrameworkElement^>(sender);
                        element->Width = Toggle(element->Width, 100.0, 110.0);
                    }
                }));

            outerSizeChanged.Attach(outer, ref new xaml::SizeChangedEventHandler(
                [state](Platform::Object^, xaml::SizeChangedEventArgs^ args)
                {
                    if (state->armed)
                    {
                        ++state->secondaryCalls;
                        if (args->NewSize.Width == args->PreviousSize.Width)
                        {
                            ++state->unexpectedArgs;
                        }
                    }
                }));

            TestServices::WindowHelper->WindowContent = tree.root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto disarm = wil::scope_exit([state]() { state->armed = false; });

            VERIFY_ARE_EQUAL(100.0, inner->ActualWidth);
            VERIFY_ARE_EQUAL(100.0, outer->ActualWidth);

            LOG_OUTPUT(L"Starting a SizeChanged-driven layout cycle.");
            state->armed = true;
            inner->Width = 110.0;
            const HRESULT hr = TryUpdateLayout(inner);
            state->armed = false;

            LOG_OUTPUT(L"UpdateLayout returned 0x%08X after %d inner and %d outer SizeChanged events.",
                static_cast<unsigned int>(hr), state->calls, state->secondaryCalls);
            VERIFY_IS_TRUE(IsLayoutCycleError(hr));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(state->calls, c_minimumCycleCalls);
            VERIFY_ARE_EQUAL(state->calls, state->toggles);
            // The content-sized parent changes size in every pass in which its child does.
            VERIFY_ARE_EQUAL(state->calls, state->secondaryCalls);
            VERIFY_ARE_EQUAL(0, state->unexpectedArgs);

            LOG_OUTPUT(L"With the handler disarmed, layout converges.");
            const HRESULT recoveryHr = TryUpdateLayout(inner);
            VERIFY_ARE_EQUAL(S_OK, recoveryHr);

            const double expectedWidth = ExpectedToggledWidth(state->toggles);
            VERIFY_ARE_EQUAL(expectedWidth, inner->Width);
            VERIFY_ARE_EQUAL(expectedWidth, inner->ActualWidth);
            VERIFY_ARE_EQUAL(expectedWidth, outer->ActualWidth);
            VERIFY_ARE_EQUAL(50.0, outer->ActualHeight);
            VERIFY_ARE_EQUAL(static_cast<float>(expectedWidth), inner->DesiredSize.Width);
        });

        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // Nothing re-arms the cycle on later ticks.
            VERIFY_ARE_EQUAL(inner->Width, inner->ActualWidth);
            VERIFY_ARE_EQUAL(inner->Width, outer->ActualWidth);
        });
    }

    void LayoutCycleIntegrationTests::VerifyLayoutUpdatedLayoutCycleFailsUpdateLayout()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        ScopedLayoutCycleTracingLevel tracing(xaml::LayoutCycleTracingLevel::High);

        auto state = std::make_shared<CycleState>();
        xaml_controls::Border^ outer = nullptr;
        xaml_controls::Border^ inner = nullptr;
        auto layoutUpdated = CreateSafeEventRegistration(xaml::FrameworkElement, LayoutUpdated);

        RunOnUIThread([&]()
        {
            auto tree = CreateCycleTree();
            outer = tree.outer;
            inner = tree.inner;
            state->target = inner;

            // LayoutUpdated has no sender, so the handler reaches the element through the shared state.
            layoutUpdated.Attach(inner, ref new wf::EventHandler<Platform::Object^>(
                [state](Platform::Object^, Platform::Object^)
                {
                    if (!state->armed || state->target == nullptr)
                    {
                        return;
                    }

                    ++state->calls;
                    if (state->toggles < state->toggleLimit)
                    {
                        ++state->toggles;
                        state->target->Height = Toggle(state->target->Height, 50.0, 60.0);
                    }
                }));

            TestServices::WindowHelper->WindowContent = tree.root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto disarm = wil::scope_exit([state]() { state->armed = false; });

            VERIFY_ARE_EQUAL(50.0, inner->ActualHeight);

            LOG_OUTPUT(L"Starting a LayoutUpdated-driven layout cycle.");
            state->armed = true;
            inner->Height = 60.0;
            const HRESULT hr = TryUpdateLayout(inner);
            state->armed = false;

            LOG_OUTPUT(L"UpdateLayout returned 0x%08X after %d LayoutUpdated events.", static_cast<unsigned int>(hr), state->calls);
            VERIFY_IS_TRUE(IsLayoutCycleError(hr));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(state->calls, c_minimumCycleCalls);
            VERIFY_ARE_EQUAL(state->calls, state->toggles);

            LOG_OUTPUT(L"With the handler disarmed, layout converges.");
            VERIFY_ARE_EQUAL(S_OK, TryUpdateLayout(inner));

            // Trigger 50 -> 60, then every toggle flips the height again.
            const double expectedHeight = (state->toggles % 2 == 0) ? 60.0 : 50.0;
            VERIFY_ARE_EQUAL(expectedHeight, inner->Height);
            VERIFY_ARE_EQUAL(expectedHeight, inner->ActualHeight);
            VERIFY_ARE_EQUAL(expectedHeight, outer->ActualHeight);
            VERIFY_ARE_EQUAL(100.0, outer->ActualWidth);

            state->target = nullptr;
        });

        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(inner->Height, inner->ActualHeight);
        });
    }

    void LayoutCycleIntegrationTests::VerifyEffectiveViewportLayoutCycleFailsUpdateLayout()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        ScopedLayoutCycleTracingLevel tracing(xaml::LayoutCycleTracingLevel::Low);

        auto state = std::make_shared<CycleState>();
        xaml_controls::Border^ outer = nullptr;
        xaml_controls::Border^ inner = nullptr;
        auto viewportChanged = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);

        RunOnUIThread([&]()
        {
            auto tree = CreateCycleTree();
            outer = tree.outer;
            inner = tree.inner;

            // Moving the element changes its effective viewport, which raises the event again.
            viewportChanged.Attach(inner,
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                [state](xaml::FrameworkElement^ sender, xaml::EffectiveViewportChangedEventArgs^)
                {
                    if (!state->armed)
                    {
                        return;
                    }

                    ++state->calls;
                    if (state->toggles < state->toggleLimit)
                    {
                        ++state->toggles;
                        const double top = Toggle(sender->Margin.Top, 0.0, 10.0);
                        sender->Margin = xaml::Thickness{ 0, top, 0, 0 };
                    }
                }));

            TestServices::WindowHelper->WindowContent = tree.root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto disarm = wil::scope_exit([state]() { state->armed = false; });

            VERIFY_ARE_EQUAL(0.0, inner->Margin.Top);
            VERIFY_ARE_EQUAL(50.0, outer->ActualHeight);

            LOG_OUTPUT(L"Starting an EffectiveViewportChanged-driven layout cycle.");
            state->armed = true;
            inner->Margin = xaml::Thickness{ 0, 10, 0, 0 };
            const HRESULT hr = TryUpdateLayout(inner);
            state->armed = false;

            LOG_OUTPUT(L"UpdateLayout returned 0x%08X after %d EffectiveViewportChanged events.", static_cast<unsigned int>(hr), state->calls);
            VERIFY_IS_TRUE(IsLayoutCycleError(hr));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(state->calls, c_minimumCycleCalls);
            VERIFY_ARE_EQUAL(state->calls, state->toggles);

            LOG_OUTPUT(L"With the handler disarmed, layout converges.");
            VERIFY_ARE_EQUAL(S_OK, TryUpdateLayout(inner));

            // Trigger 0 -> 10, then every toggle flips the margin again.
            const double expectedTop = (state->toggles % 2 == 0) ? 10.0 : 0.0;
            VERIFY_ARE_EQUAL(expectedTop, inner->Margin.Top);
            const auto offset = inner->TransformToVisual(outer)->TransformPoint(wf::Point(0, 0));
            VERIFY_ARE_EQUAL(static_cast<float>(expectedTop), offset.Y);
            VERIFY_ARE_EQUAL(0.0f, offset.X);
            VERIFY_ARE_EQUAL(50.0 + expectedTop, outer->ActualHeight);
        });

        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(50.0 + inner->Margin.Top, outer->ActualHeight);
        });
    }

    void LayoutCycleIntegrationTests::VerifyLayoutConvergingInWarningWindowSucceeds()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        ScopedLayoutCycleTracingLevel tracing(xaml::LayoutCycleTracingLevel::None);

        auto state = std::make_shared<CycleState>();
        xaml_controls::Border^ outer = nullptr;
        xaml_controls::Border^ inner = nullptr;
        auto innerSizeChanged = CreateSafeEventRegistration(xaml::FrameworkElement, SizeChanged);

        RunOnUIThread([&]()
        {
            auto tree = CreateCycleTree();
            outer = tree.outer;
            inner = tree.inner;

            // Toggles the width until 'toggleLimit' toggles have been made; later events only count.
            innerSizeChanged.Attach(inner, ref new xaml::SizeChangedEventHandler(
                [state](Platform::Object^ sender, xaml::SizeChangedEventArgs^)
                {
                    if (!state->armed)
                    {
                        return;
                    }

                    ++state->calls;
                    if (state->toggles < state->toggleLimit)
                    {
                        ++state->toggles;
                        auto element = safe_cast<xaml::FrameworkElement^>(sender);
                        element->Width = Toggle(element->Width, 100.0, 110.0);
                    }
                }));

            TestServices::WindowHelper->WindowContent = tree.root;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto disarm = wil::scope_exit([state]() { state->armed = false; });

            // Starts from a settled 100 wide element, changes it to 110 and lets the handler react.
            auto runCycle = [&](int toggleLimit) -> HRESULT
            {
                state->armed = false;
                inner->Width = 100.0;
                const HRESULT settleHr = TryUpdateLayout(inner);
                VERIFY_ARE_EQUAL(S_OK, settleHr);
                VERIFY_ARE_EQUAL(100.0, inner->ActualWidth);

                state->calls = 0;
                state->toggles = 0;
                state->toggleLimit = toggleLimit;
                state->armed = true;
                inner->Width = 110.0;
                const HRESULT hr = TryUpdateLayout(inner);
                state->armed = false;
                return hr;
            };

            LOG_OUTPUT(L"Calibrating: an unlimited cycle makes layout give up.");
            const HRESULT unlimitedHr = runCycle(INT_MAX);
            const int exhaustedCalls = state->calls;
            LOG_OUTPUT(L"Unlimited cycle: 0x%08X after %d SizeChanged events.", static_cast<unsigned int>(unlimitedHr), exhaustedCalls);
            VERIFY_IS_TRUE(IsLayoutCycleError(unlimitedHr));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(exhaustedCalls, c_minimumCycleCalls);

            LOG_OUTPUT(L"One toggle fewer: layout settles in the last allowed pass and succeeds.");
            const HRESULT convergedHr = runCycle(exhaustedCalls - 1);
            VERIFY_ARE_EQUAL(S_OK, convergedHr);
            // The handler runs once more for the final (non-toggling) size change.
            VERIFY_ARE_EQUAL(exhaustedCalls, state->calls);
            VERIFY_ARE_EQUAL(exhaustedCalls - 1, state->toggles);
            const double convergedWidth = ExpectedToggledWidth(exhaustedCalls - 1);
            VERIFY_ARE_EQUAL(convergedWidth, inner->Width);
            VERIFY_ARE_EQUAL(convergedWidth, inner->ActualWidth);
            VERIFY_ARE_EQUAL(convergedWidth, outer->ActualWidth);

            LOG_OUTPUT(L"Exactly as many toggles as the calibration run: the cycle fails again.");
            const HRESULT exhaustedHr = runCycle(exhaustedCalls);
            VERIFY_IS_TRUE(IsLayoutCycleError(exhaustedHr));
            VERIFY_ARE_EQUAL(exhaustedCalls, state->calls);
            VERIFY_ARE_EQUAL(exhaustedCalls, state->toggles);

            LOG_OUTPUT(L"With the handler disarmed, layout converges.");
            VERIFY_ARE_EQUAL(S_OK, TryUpdateLayout(inner));
            VERIFY_ARE_EQUAL(ExpectedToggledWidth(exhaustedCalls), inner->ActualWidth);
        });

        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(inner->Width, inner->ActualWidth);
        });
    }

    void LayoutCycleIntegrationTests::VerifyInvalidationInsideWarningWindowStoresContexts()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        ScopedLayoutCycleTracingLevel tracing(xaml::LayoutCycleTracingLevel::None);

        // A layout cycle debug break level other than None would break into the debugger from the invalidations.
        bool debugBreakDisabled = false;
        RunOnUIThread([&]()
        {
            debugBreakDisabled = xaml::Application::Current->DebugSettings->LayoutCycleDebugBreakLevel == xaml::LayoutCycleDebugBreakLevel::None;
        });
        if (!debugBreakDisabled)
        {
            WEX::Logging::Log::Comment(L"LayoutCycleDebugBreakLevel is not None in this host; skipping.");
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped);
            return;
        }

        // 'target' is the Canvas child the handler invalidates on every call, 'invalidation' says which of its passes.
        struct CanvasChildInvalidation { bool measure = false; bool arrange = false; };
        auto state = std::make_shared<CycleState>();
        auto invalidation = std::make_shared<CanvasChildInvalidation>();
        xaml_controls::Border^ inner = nullptr;
        xaml_shapes::Rectangle^ canvasChild = nullptr;
        xaml_controls::Canvas^ measuredCanvasChild = nullptr;
        auto innerSizeChanged = CreateSafeEventRegistration(xaml::FrameworkElement, SizeChanged);
        // On every path: clear the element the layout cycles record (the hook has no getter; the product records an
        // element only when layout fails) and release the elements on the UI thread.
        auto cleanupCycle = wil::scope_exit([&]()
        {
            try
            {
                TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
            }
            catch (...)
            {
                LOG_OUTPUT(L"Clearing the last layout exception element failed.");
            }
            try
            {
                RunOnUIThread([&]() { inner = nullptr; canvasChild = nullptr; measuredCanvasChild = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the layout cycle elements failed.");
            }
        });

        RunOnUIThread([&]()
        {
            auto tree = CreateCycleTree();
            inner = tree.inner;

            // Canvas children are outside parent-driven layout. The Rectangle has nothing that makes its Canvas
            // measure it; the Canvas child is measured because its Border child puts it on the measure path.
            // Only the measured element keeps layout storage, which an invalidation needs to store a warning context.
            canvasChild = ref new xaml_shapes::Rectangle();
            canvasChild->Width = 20;
            canvasChild->Height = 20;
            auto measuredContent = ref new xaml_controls::Border();
            measuredContent->Width = 30;
            measuredContent->Height = 30;
            measuredCanvasChild = ref new xaml_controls::Canvas();
            measuredCanvasChild->Children->Append(measuredContent);
            auto canvas = ref new xaml_controls::Canvas();
            canvas->Children->Append(canvasChild);
            canvas->Children->Append(measuredCanvasChild);
            tree.root->Children->Append(canvas);

            innerSizeChanged.Attach(inner, ref new xaml::SizeChangedEventHandler(
                [state, invalidation](Platform::Object^ sender, xaml::SizeChangedEventArgs^)
                {
                    if (!state->armed)
                    {
                        return;
                    }

                    ++state->calls;
                    auto element = safe_cast<xaml::FrameworkElement^>(sender);
                    element->Width = Toggle(element->Width, 100.0, 110.0);
                    if (state->target != nullptr)
                    {
                        ++state->secondaryCalls;
                        if (invalidation->measure)
                        {
                            state->target->InvalidateMeasure();
                        }
                        if (invalidation->arrange)
                        {
                            state->target->InvalidateArrange();
                        }
                    }
                }));

            TestServices::WindowHelper->WindowContent = tree.root;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Warning contexts accumulate on the UI thread (counting them does not discard them), so each cycle is
        // measured by how many contexts it adds.
        size_t storedContexts = 0;
        auto runCycle = [&](xaml::FrameworkElement^ target, bool measure, bool arrange) -> size_t
        {
            HRESULT hr = S_OK;
            RunOnUIThread([&]()
            {
                auto disarm = wil::scope_exit([state, invalidation]()
                {
                    state->armed = false;
                    state->target = nullptr;
                    invalidation->measure = false;
                    invalidation->arrange = false;
                });
                state->calls = 0;
                state->secondaryCalls = 0;
                state->target = target;
                invalidation->measure = measure;
                invalidation->arrange = arrange;
                state->armed = true;
                inner->Width = Toggle(inner->Width, 100.0, 110.0);
                hr = TryUpdateLayout(inner);
            });
            LOG_OUTPUT(L"UpdateLayout returned 0x%08X after %d SizeChanged events and %d Canvas child invalidations.",
                static_cast<unsigned int>(hr), state->calls, state->secondaryCalls);
            VERIFY_IS_TRUE(IsLayoutCycleError(hr));
            VERIFY_IS_GREATER_THAN_OR_EQUAL(state->calls, c_minimumCycleCalls);
            VERIFY_ARE_EQUAL(state->calls, state->secondaryCalls);

            const size_t total = CountStowedWarningContexts();
            VERIFY_IS_GREATER_THAN_OR_EQUAL(total, storedContexts);
            const size_t added = total - storedContexts;
            storedContexts = total;
            LOG_OUTPUT(L"Stowed warning contexts: %u (%u added by this cycle)", static_cast<unsigned int>(total), static_cast<unsigned int>(added));

            RunOnUIThread([&]()
            {
                LOG_OUTPUT(L"With the handler disarmed, layout converges.");
                VERIFY_ARE_EQUAL(S_OK, TryUpdateLayout(inner));
                VERIFY_ARE_EQUAL(inner->Width, inner->ActualWidth);
            });
            return added;
        };

        LOG_OUTPUT(L"Positive control: without a layout cycle no warning contexts are stowed.");
        VERIFY_ARE_EQUAL(static_cast<size_t>(0), CountStowedWarningContexts());

        LOG_OUTPUT(L"A layout cycle that invalidates the measure and arrange of the never-measured Rectangle.");
        const size_t unmeasuredChildContexts = runCycle(canvasChild, true, true);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(unmeasuredChildContexts, static_cast<size_t>(1));

        LOG_OUTPUT(L"The same cycle invalidating the measure of the measured Canvas child stores additional warning contexts.");
        const size_t measureContexts = runCycle(measuredCanvasChild, true, false);
        VERIFY_IS_GREATER_THAN(measureContexts, unmeasuredChildContexts);

        LOG_OUTPUT(L"The same cycle invalidating the arrange of the measured Canvas child stores additional warning contexts.");
        const size_t arrangeContexts = runCycle(measuredCanvasChild, false, true);
        VERIFY_IS_GREATER_THAN(arrangeContexts, unmeasuredChildContexts);

        TestServices::WindowHelper->SetLastLayoutExceptionElement(nullptr);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(inner->Width, inner->ActualWidth);
            VERIFY_ARE_EQUAL(20.0, canvasChild->ActualWidth);
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Layout
