// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "LayoutManagerIntegrationTests.h"

#include <Layout.CustomTypes.h>
#include <DisableErrorReportingScopeGuard.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>

using namespace test_infra;
using namespace ::Tests::Native::External::Framework::Layout;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    ref class InvalidateViewportHelper : public xaml::FrameworkElement
    {
        public:
        // InvalidateViewport is protected. So in order to call it we create a subclass
        // of FrameworkElement and invoke InvalidateViewport from there
        static void InvalidateViewport(xaml::FrameworkElement^ element)
        {
            element->InvalidateViewport();
        }
    };
    bool LayoutManagerIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool LayoutManagerIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool LayoutManagerIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void LayoutManagerIntegrationTests::ValidateEffectiveViewportChanged()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        bool eventFired = false;
        ViewportUserControl^ vuc = nullptr;
        CompositeTransform^ transform = nullptr;
        Border^ b0 = nullptr;
        Border^ b1 = nullptr;
        Border^ b2 = nullptr;
        Border^ b3 = nullptr;
        Border^ b4 = nullptr;
        Border^ b5 = nullptr;

        auto eventReg0 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);
        auto eventReg1 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);
        auto eventReg2 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);
        auto eventReg3 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);
        auto eventReg4 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);
        auto eventReg5 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);

        LOG_OUTPUT(L"Build a new visual tree and verify that the event fires with the correct values.");
        RunOnUIThread([&]()
        {
            b0 = ref new Border;
            b0->Height = 50;
            b0->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            b1 = ref new Border;
            b1->Height = 50;
            b1->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);

            b2 = ref new Border;
            b2->Height = 50;
            b2->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Green);

            b3 = ref new Border;
            b3->Height = 50;
            b3->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            b4 = ref new Border;
            b4->Height = 50;
            b4->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Blue);

            b5 = ref new Border;
            b5->Height = 50;
            b5->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Green);

            transform = ref new CompositeTransform;

            auto sp = ref new StackPanel;
            sp->Width = 100;
            sp->RenderTransform = transform;
            sp->RenderTransformOrigin = ::Windows::Foundation::Point(0.5, 0.0);

            vuc = ref new ViewportUserControl;
            vuc->Width = 100;
            vuc->Height = 100;

            auto c = ref new Canvas;

            auto g = ref new Grid;
            g->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Yellow);

            sp->Children->Append(b0);
            sp->Children->Append(b1);
            sp->Children->Append(b2);
            sp->Children->Append(b3);
            sp->Children->Append(b4);
            sp->Children->Append(b5);
            c->Children->Append(sp);
            vuc->Content = c;
            g->Children->Append(vuc);
            TestServices::WindowHelper->WindowContent = g;

            eventReg0.Attach(
                safe_cast<xaml::FrameworkElement^>(b0),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [&eventFired](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                eventFired = true;
                VERIFY_ARE_EQUAL(0.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(0.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Height);
            }));

            eventReg1.Attach(
                safe_cast<xaml::FrameworkElement^>(b1),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(0.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-50.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Height);
            }));

            eventReg2.Attach(
                safe_cast<xaml::FrameworkElement^>(b2),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(0.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-100.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Height);
            }));

            eventReg3.Attach(
                safe_cast<xaml::FrameworkElement^>(b3),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(0.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-150.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Height);
            }));

            eventReg4.Attach(
                safe_cast<xaml::FrameworkElement^>(b4),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(0.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-200.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Height);
            }));

            eventReg5.Attach(
                safe_cast<xaml::FrameworkElement^>(b5),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(0.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-250.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(100.0f, e->EffectiveViewport.Height);
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(eventFired);

        LOG_OUTPUT(L"Verify that the event does not fire if values do not change, even when the viewport is explicitly invalidated.");
        eventFired = false;
        RunOnUIThread([&]()
        {
            InvalidateViewportHelper::InvalidateViewport(vuc);

            eventReg0.Detach();
            eventReg1.Detach();
            eventReg2.Detach();
            eventReg3.Detach();
            eventReg4.Detach();
            eventReg5.Detach();

            eventReg0.Attach(
                safe_cast<xaml::FrameworkElement^>(b0),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [&eventFired](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                eventFired = true;
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_FALSE(eventFired);

        LOG_OUTPUT(L"Verify that the event fires again with the correct values after modifying translations and scales.");
        RunOnUIThread([&]()
        {
            transform->TranslateY = 50.0;
            transform->ScaleX = 2.0;
            transform->ScaleY = 2.0;
            InvalidateViewportHelper::InvalidateViewport(vuc);

            eventReg0.Detach();
            eventReg0.Attach(
                safe_cast<xaml::FrameworkElement^>(b0),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [&eventFired](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                eventFired = true;
                VERIFY_ARE_EQUAL(25.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-25.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Height);
            }));

            eventReg1.Attach(
                safe_cast<xaml::FrameworkElement^>(b1),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(25.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-75.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Height);
            }));

            eventReg2.Attach(
                safe_cast<xaml::FrameworkElement^>(b2),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(25.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-125.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Height);
            }));

            eventReg3.Attach(
                safe_cast<xaml::FrameworkElement^>(b3),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(25.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-175.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Height);
            }));

            eventReg4.Attach(
                safe_cast<xaml::FrameworkElement^>(b4),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(25.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-225.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Height);
            }));

            eventReg5.Attach(
                safe_cast<xaml::FrameworkElement^>(b5),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                VERIFY_ARE_EQUAL(25.0f, e->EffectiveViewport.X);
                VERIFY_ARE_EQUAL(-275.0f, e->EffectiveViewport.Y);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Width);
                VERIFY_ARE_EQUAL(50.0f, e->EffectiveViewport.Height);
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(eventFired);
    }

    void LayoutManagerIntegrationTests::ValidateEffectiveViewportChangedUnregistration()
    {
        TestCleanupWrapper cleanup;
        ViewportUserControl^ vuc = nullptr;
        auto eventReg0 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);
        auto eventReg1 = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);

        LOG_OUTPUT(L"Build a new visual tree and attach two EffectiveViewportChanged events on the same target.");
        RunOnUIThread([&]()
        {
            auto b = ref new Border;
            b->Height = 50;
            b->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            vuc = ref new ViewportUserControl;
            vuc->Width = 100;
            vuc->Height = 100;

            auto g = ref new Grid;

            vuc->Content = b;
            g->Children->Append(vuc);
            TestServices::WindowHelper->WindowContent = g;

            eventReg0.Attach(
                safe_cast<xaml::FrameworkElement^>(b),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                // This event does nothing, but we need to attach it.
                // Otherwise, the effective viewport walk won't occur.
            }));

            eventReg1.Attach(
                safe_cast<xaml::FrameworkElement^>(b),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                // This event does nothing, but we need to attach it.
                // Otherwise, the effective viewport walk won't occur.
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Detach one of the events and invalidate the viewport.");
        RunOnUIThread([&]()
        {
            eventReg1.Detach();
            InvalidateViewportHelper::InvalidateViewport(vuc);
        });
        TestServices::WindowHelper->WaitForIdle();

        // We're clearing the LF_WANTS_VIEWPORT flag on the target, but we
        // go ahead and clear the LF_CONTRIBUTES_TO_VIEWPORT flag on the
        // ancestors. During the next effective viewport walk, this flag will
        // be cleared and not restored.
        LOG_OUTPUT(L"Detach the other event (which cleans the target but not the ancestors) and invalidate the viewport.");
        RunOnUIThread([&]()
        {
            eventReg0.Detach();
            InvalidateViewportHelper::InvalidateViewport(vuc);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Invalidate the viewport once more.");
        RunOnUIThread([&]()
        {
            InvalidateViewportHelper::InvalidateViewport(vuc);
        });
        TestServices::WindowHelper->WaitForIdle();
    }

    void LayoutManagerIntegrationTests::ValidateEffectiveViewportChangedWithNonInvertibleTransform()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        ViewportUserControl^ vuc = nullptr;
        ScaleTransform^ scale = nullptr;
        Border^ b = nullptr;
        bool sawInvalidViewport = false;
        bool sawFiniteViewport = false;

        auto eventReg = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);

        LOG_OUTPUT(L"Build a viewport whose content is scaled by a non-zero factor.");
        RunOnUIThread([&]()
        {
            b = ref new Border;
            b->Height = 50;
            b->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            scale = ref new ScaleTransform;
            scale->ScaleX = 1.0;
            scale->ScaleY = 1.0;

            auto content = ref new Grid;
            content->RenderTransform = scale;
            content->Children->Append(b);

            vuc = ref new ViewportUserControl;
            vuc->Width = 100;
            vuc->Height = 100;
            vuc->Content = content;

            auto g = ref new Grid;
            g->Children->Append(vuc);
            TestServices::WindowHelper->WindowContent = g;

            eventReg.Attach(
                safe_cast<xaml::FrameworkElement^>(b),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [&](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                if (std::isinf(e->EffectiveViewport.Width))
                {
                    sawInvalidViewport = true;
                }
                else
                {
                    sawFiniteViewport = true;
                }
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(sawFiniteViewport);

        // A ScaleY of 0 is singular, so the global -> local conversion in the viewport walk has no
        // inverse. Before the guard this failed the whole layout pass instead of reporting a viewport.
        LOG_OUTPUT(L"Scale the content to 0 and run the viewport walk.");
        sawInvalidViewport = false;
        sawFiniteViewport = false;
        RunOnUIThread([&]()
        {
            scale->ScaleY = 0.0;
            InvalidateViewportHelper::InvalidateViewport(vuc);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(sawInvalidViewport);
        VERIFY_IS_FALSE(sawFiniteViewport);

        // The walk must also recover: a failed pass that leaves the viewport dirty flags inconsistent
        // stops the target from ever being visited again.
        LOG_OUTPUT(L"Restore the scale and verify the target is still served by the walk.");
        sawInvalidViewport = false;
        sawFiniteViewport = false;
        RunOnUIThread([&]()
        {
            scale->ScaleY = 1.0;
            InvalidateViewportHelper::InvalidateViewport(vuc);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(sawFiniteViewport);
        VERIFY_IS_FALSE(sawInvalidViewport);
    }

    void LayoutManagerIntegrationTests::ValidateEffectiveViewportChangedWithNonInvertibleTransformBetweenViewports()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        // Effective and max viewports reported to the listener, shared with the handler.
        struct ReportedViewport { wf::Rect effective; wf::Rect max; };
        auto viewports = std::make_shared<std::vector<ReportedViewport>>();
        ViewportUserControl^ outer = nullptr;
        ViewportUserControl^ inner = nullptr;
        Border^ innerHost = nullptr;
        StackPanel^ outerContent = nullptr;
        ScaleTransform^ scale = nullptr;
        MatrixTransform^ hostTransform = nullptr;
        auto eventReg = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);
        // Release the XAML objects on the UI thread on every path, also after a failed check.
        auto releaseElements = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    outer = nullptr; inner = nullptr; innerHost = nullptr; outerContent = nullptr; scale = nullptr; hostTransform = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the viewport test objects failed.");
            }
        });

        auto takeViewports = [viewports]()
        {
            std::vector<ReportedViewport> result;
            RunOnUIThread([&]() { result.swap(*viewports); });
            for (const auto& reported : result)
            {
                const auto& ev = reported.effective;
                const auto& mv = reported.max;
                LOG_OUTPUT(L"  effective (%f, %f, %f, %f) max (%f, %f, %f, %f)",
                    ev.X, ev.Y, ev.Width, ev.Height, mv.X, mv.Y, mv.Width, mv.Height);
            }
            return result;
        };
        auto isInvalid = [](const wf::Rect& rect) { return std::isinf(rect.Width) && rect.Width < 0; };
        // The documented "no usable viewport" value: an empty rect at +infinity with -infinity extents.
        auto isInvalidSentinel = [](const wf::Rect& rect)
        {
            const float inf = std::numeric_limits<float>::infinity();
            return rect.X == inf && rect.Y == inf && rect.Width == -inf && rect.Height == -inf;
        };
        auto allInvalid = [&](const std::vector<ReportedViewport>& reported)
        {
            return std::all_of(reported.begin(), reported.end(), [&](const ReportedViewport& r)
            {
                return isInvalidSentinel(r.effective) && isInvalidSentinel(r.max);
            });
        };

        LOG_OUTPUT(L"A 100x100 viewport at the top of a 200x200 viewport; the listener fills the inner viewport.");
        RunOnUIThread([&]()
        {
            auto listener = ref new Border;
            listener->Height = 100;
            listener->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            scale = ref new ScaleTransform;
            inner = ref new ViewportUserControl;
            inner->Width = 100;
            inner->Height = 100;
            inner->RenderTransform = scale;
            inner->Content = listener;

            // The host sits between the two viewports: its transform is part of the inner viewport's
            // transform to the outer viewport, but not of the listener's transform to the inner viewport.
            hostTransform = ref new MatrixTransform;
            hostTransform->Matrix = MatrixHelper::Identity;
            innerHost = ref new Border;
            innerHost->RenderTransform = hostTransform;
            innerHost->Child = inner;

            auto spacer = ref new Border;
            spacer->Height = 150;
            outerContent = ref new StackPanel;
            outerContent->Children->Append(innerHost);
            outerContent->Children->Append(spacer);

            outer = ref new ViewportUserControl;
            outer->Width = 200;
            outer->Height = 200;
            outer->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            outer->VerticalAlignment = xaml::VerticalAlignment::Top;
            outer->Content = outerContent;

            auto root = ref new Grid;
            root->Children->Append(outer);
            TestServices::WindowHelper->WindowContent = root;

            eventReg.Attach(
                safe_cast<xaml::FrameworkElement^>(listener),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [viewports](xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                viewports->push_back({ e->EffectiveViewport, e->MaxViewport });
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        auto reported = takeViewports();
        VERIFY_IS_FALSE(reported.empty());
        VERIFY_IS_TRUE(std::none_of(reported.begin(), reported.end(), [&](const ReportedViewport& r) { return isInvalid(r.effective); }));

        // A ScaleY of 0 on the inner viewport makes its transform to the outer viewport singular, so the
        // global -> local conversion through the viewport chain has no inverse.
        LOG_OUTPUT(L"Scale the inner viewport to 0 and run the viewport walk.");
        RunOnUIThread([&]()
        {
            scale->ScaleY = 0.0;
            InvalidateViewportHelper::InvalidateViewport(outer);
        });
        TestServices::WindowHelper->WaitForIdle();

        reported = takeViewports();
        VERIFY_IS_FALSE(reported.empty());
        VERIFY_IS_TRUE(allInvalid(reported));

        LOG_OUTPUT(L"Restore the scale: the listener gets the 100x100 viewport again.");
        RunOnUIThread([&]()
        {
            scale->ScaleY = 1.0;
            InvalidateViewportHelper::InvalidateViewport(outer);
        });
        TestServices::WindowHelper->WaitForIdle();

        reported = takeViewports();
        VERIFY_IS_FALSE(reported.empty());
        VERIFY_IS_FALSE(isInvalid(reported.back().effective));
        VERIFY_ARE_EQUAL(0.0f, reported.back().effective.Y);
        VERIFY_ARE_EQUAL(100.0f, reported.back().effective.Width);
        VERIFY_ARE_EQUAL(100.0f, reported.back().effective.Height);

        // A rank-1 matrix on the host is singular but, unlike a 0 scale, keeps a non-empty bounding box for
        // the inner viewport, so the visible part of the viewports is non-empty. The listener's own
        // transform to the inner viewport stays invertible; only the viewport chain has no inverse.
        LOG_OUTPUT(L"Give the element between the viewports a singular transform and run the viewport walk.");
        RunOnUIThread([&]()
        {
            hostTransform->Matrix = MatrixHelper::FromElements(1, 1, 1, 1, 0, 0);
            InvalidateViewportHelper::InvalidateViewport(outer);
        });
        TestServices::WindowHelper->WaitForIdle();

        reported = takeViewports();
        VERIFY_IS_FALSE(reported.empty());
        VERIFY_IS_TRUE(allInvalid(reported));

        LOG_OUTPUT(L"Restore the host transform: the listener gets the 100x100 viewport again.");
        RunOnUIThread([&]()
        {
            hostTransform->Matrix = MatrixHelper::Identity;
            InvalidateViewportHelper::InvalidateViewport(outer);
        });
        TestServices::WindowHelper->WaitForIdle();

        reported = takeViewports();
        VERIFY_IS_FALSE(reported.empty());
        VERIFY_IS_FALSE(isInvalid(reported.back().effective));
        VERIFY_ARE_EQUAL(0.0f, reported.back().effective.Y);
        VERIFY_ARE_EQUAL(100.0f, reported.back().effective.Width);
        VERIFY_ARE_EQUAL(100.0f, reported.back().effective.Height);

        // Below the 150 high spacer only the top 50 pixels of the inner viewport are inside the outer viewport.
        LOG_OUTPUT(L"Move the inner viewport below the spacer.");
        RunOnUIThread([&]()
        {
            outerContent->Children->RemoveAt(0);
            outerContent->Children->Append(innerHost);
        });
        TestServices::WindowHelper->WaitForIdle();

        reported = takeViewports();
        VERIFY_IS_FALSE(reported.empty());
        VERIFY_IS_FALSE(isInvalid(reported.back().effective));
        VERIFY_ARE_EQUAL(0.0f, reported.back().effective.Y);
        VERIFY_ARE_EQUAL(100.0f, reported.back().effective.Width);
        VERIFY_ARE_EQUAL(50.0f, reported.back().effective.Height);
    }

    void LayoutManagerIntegrationTests::ThrowsExceptionOnInvalidateViewportForNonScrollers()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            // Calling InvalidateViewport on an element that has been
            // registered as a scroller should succeed.
            ViewportUserControl^ scroller = ref new ViewportUserControl;
            InvalidateViewportHelper::InvalidateViewport(scroller);

            // Calling InvalidateViewport on an element that has *not* been
            // registered as a scroller should throw an exception.
            Border^ nonScroller = ref new Border;
            VERIFY_THROWS_WINRT(
                InvalidateViewportHelper::InvalidateViewport(nonScroller),
                Platform::Exception^);
        });
    }

    void LayoutManagerIntegrationTests::ValidateStaticInvalidateViewportRaisesEffectiveViewportChanged()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverride(wf::Size(400, 400));

        int eventCount = 0;
        wf::Rect lastEffectiveViewport = {};
        Grid^ scrollPort = nullptr;
        TranslateTransform^ transform = nullptr;
        auto eventReg = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);

        LOG_OUTPUT(L"Register a plain Grid as a scroll port and listen to the effective viewport of its content.");
        RunOnUIThread([&]()
        {
            transform = ref new TranslateTransform;

            auto content = ref new Border;
            content->Width = 300;
            content->Height = 100;
            content->RenderTransform = transform;

            auto canvas = ref new Canvas;
            canvas->Children->Append(content);

            scrollPort = ref new Grid;
            scrollPort->Width = 100;
            scrollPort->Height = 100;
            scrollPort->Children->Append(canvas);
            xaml::UIElement::RegisterAsScrollPort(scrollPort);

            TestServices::WindowHelper->WindowContent = scrollPort;

            eventReg.Attach(
                safe_cast<xaml::FrameworkElement^>(content),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [&eventCount, &lastEffectiveViewport](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                ++eventCount;
                lastEffectiveViewport = e->EffectiveViewport;
            }));
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(eventCount > 0);
        VERIFY_ARE_EQUAL(0.0f, lastEffectiveViewport.X);
        VERIFY_ARE_EQUAL(0.0f, lastEffectiveViewport.Y);
        VERIFY_ARE_EQUAL(100.0f, lastEffectiveViewport.Width);
        VERIFY_ARE_EQUAL(100.0f, lastEffectiveViewport.Height);
        const int initialEventCount = eventCount;

        LOG_OUTPUT(L"Move the content with a render transform. No layout pass runs, so the effective viewport is not re-evaluated.");
        RunOnUIThread([&]()
        {
            transform->X = -50.0;
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(initialEventCount, eventCount);

        LOG_OUTPUT(L"Invalidate the viewport twice with UIElement.InvalidateViewport and verify that a single event reports the moved viewport.");
        RunOnUIThread([&]()
        {
            xaml::UIElement::InvalidateViewport(scrollPort);
            xaml::UIElement::InvalidateViewport(scrollPort);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(initialEventCount + 1, eventCount);
        VERIFY_ARE_EQUAL(50.0f, lastEffectiveViewport.X);
        VERIFY_ARE_EQUAL(0.0f, lastEffectiveViewport.Y);
        VERIFY_ARE_EQUAL(100.0f, lastEffectiveViewport.Width);
        VERIFY_ARE_EQUAL(100.0f, lastEffectiveViewport.Height);

        LOG_OUTPUT(L"Invalidate again without moving the content and verify that the event does not fire.");
        RunOnUIThread([&]()
        {
            xaml::UIElement::InvalidateViewport(scrollPort);
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_ARE_EQUAL(initialEventCount + 1, eventCount);
    }

    void LayoutManagerIntegrationTests::ThrowsExceptionOnStaticInvalidateViewportForNonScrollers()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            Grid^ scroller = ref new Grid;
            xaml::UIElement::RegisterAsScrollPort(scroller);
            xaml::UIElement::InvalidateViewport(scroller);

            Border^ nonScroller = ref new Border;
            VERIFY_THROWS_WINRT(
                xaml::UIElement::InvalidateViewport(nonScroller),
                Platform::Exception^);

            VERIFY_THROWS_WINRT(
                xaml::UIElement::InvalidateViewport(nullptr),
                Platform::InvalidArgumentException^);
        });
    }

    void LayoutManagerIntegrationTests::ThrowsExceptionOnStaticInvalidateViewportFromAnotherXamlThread()
    {
        TestCleanupWrapper cleanup;
        Grid^ scrollPort = nullptr;

        RunOnUIThread([&]()
        {
            scrollPort = ref new Grid;
            xaml::UIElement::RegisterAsScrollPort(scrollPort);
        });

        LOG_OUTPUT(L"Call UIElement.InvalidateViewport from a second XAML thread with a scroll port owned by the UI thread.");
        HRESULT setupResult = E_FAIL;
        HRESULT callResult = S_OK;
        std::thread otherXamlThread([&]()
        {
            setupResult = ::RoInitialize(RO_INIT_SINGLETHREADED);
            if (FAILED(setupResult))
            {
                return;
            }

            try
            {
                auto queueController = Microsoft::UI::Dispatching::DispatcherQueueController::CreateOnCurrentThread();
                auto xamlManager = Microsoft::UI::Xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();

                try
                {
                    xaml::UIElement::InvalidateViewport(scrollPort);
                }
                catch (Platform::Exception^ e)
                {
                    callResult = e->HResult;
                }

                delete xamlManager;
                MSG msg = {};
                while (::PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
                {
                    ::DispatchMessage(&msg);
                }
                queueController->ShutdownQueue();
            }
            catch (Platform::Exception^ e)
            {
                setupResult = e->HResult;
            }

            ::RoUninitialize();
        });
        otherXamlThread.join();

        VERIFY_SUCCEEDED(setupResult);
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, callResult);
    }

    void LayoutManagerIntegrationTests::ThrowsExceptionIfLayoutIsInvalidatedDuringViewportWalk()
    {
        TestCleanupWrapper cleanup;
        ViewportUserControl^ vuc = nullptr;
        auto eventReg = CreateSafeEventRegistration(xaml::FrameworkElement, EffectiveViewportChanged);

        // Ensure the validity of this scenario by letting the LayoutManager
        // run normally once.
        RunOnUIThread([&]()
        {
            auto b = ref new Border;
            b->Height = 50;
            b->Background = ref new SolidColorBrush(Microsoft::UI::Colors::Red);

            vuc = ref new ViewportUserControl;
            vuc->Width = 100;
            vuc->Height = 100;

            auto g = ref new Grid;

            vuc->Content = b;
            g->Children->Append(vuc);
            TestServices::WindowHelper->WindowContent = g;

            eventReg.Attach(
                safe_cast<xaml::FrameworkElement^>(b),
                ref new wf::TypedEventHandler<xaml::FrameworkElement^, xaml::EffectiveViewportChangedEventArgs^>(
                    [](Platform::Object^ sender, xaml::EffectiveViewportChangedEventArgs^ e)
            {
                // This event does nothing, but we need to attach it.
                // Otherwise, the effective viewport walk won't occur.
            }));
        });
        TestServices::WindowHelper->WaitForIdle();
    }


} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Layout