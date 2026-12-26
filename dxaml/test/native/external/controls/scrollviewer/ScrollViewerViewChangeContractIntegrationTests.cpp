// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerViewChangeContractIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <DisableErrorReportingScopeGuard.h>
#include <ControlHelper.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>
#include <xcperrorresource.h>
#include <collection.h>
#include <functional>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
namespace sh = ::Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        const std::wstring c_ns = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ";
        const float c_nan = std::numeric_limits<float>::quiet_NaN();
        const double c_inf = std::numeric_limits<double>::infinity();

        Platform::IBox<double>^ D(double value) { return ref new Platform::Box<double>(value); }
        Platform::IBox<float>^ F(float value) { return ref new Platform::Box<float>(value); }

        // Runs action on the UI thread; returns the HRESULT of a WinRT exception it threw, S_OK otherwise.
        HRESULT TryOnUIThread(const std::function<void()>& action)
        {
            HRESULT hr = S_OK;
            RunOnUIThread([&]()
            {
                try { action(); }
                catch (Platform::Exception^ e) { hr = e->HResult; }
            });
            return hr;
        }

        // 200x200 top-left ScrollViewer (Auto scroll bars, zoom enabled) over a Rectangle named 'content'.
        xaml_controls::ScrollViewer^ LoadScrollViewer(int width, int height, const std::wstring& svAttributes = L"", const std::wstring& contentAttributes = L"")
        {
            const std::wstring markup = L"<ScrollViewer" + c_ns +
                L"Width='200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top' HorizontalScrollBarVisibility='Auto' "
                L"VerticalScrollBarVisibility='Auto' ZoomMode='Enabled' " + svAttributes + L"><Rectangle x:Name='content' Fill='Red' Width='" +
                std::to_wstring(width) + L"' Height='" + std::to_wstring(height) + L"' " + contentAttributes + L"/></ScrollViewer>";
            return sh::LoadContent<xaml_controls::ScrollViewer>(ref new Platform::String(markup.c_str()));
        }

        struct ViewEventCounts
        {
            int changing = 0;
            int intermediate = 0;
            int final = 0;
        };

        // Counts ViewChanging and (intermediate/final) ViewChanged; handler state is declared before the registrations.
        class ViewEventRecorder
        {
        public:
            std::shared_ptr<ViewEventCounts> counts = std::make_shared<ViewEventCounts>();
            std::shared_ptr<Event> finalChanged = std::make_shared<Event>();

            explicit ViewEventRecorder(xaml_controls::ScrollViewer^ scrollViewer)
            {
                auto counts2 = counts;
                auto finalChanged2 = finalChanged;
                m_changing.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangingEventArgs^>(
                    [counts2](Platform::Object^, xaml_controls::ScrollViewerViewChangingEventArgs^) { ++counts2->changing; }));
                m_changed.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                    [counts2, finalChanged2](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                    {
                        if (args->IsIntermediate)
                        {
                            ++counts2->intermediate;
                        }
                        else
                        {
                            ++counts2->final;
                            finalChanged2->Set();
                        }
                    }));
            }

            ViewEventCounts Read()
            {
                ViewEventCounts result;
                RunOnUIThread([&]() { result = *counts; });
                return result;
            }

            void Reset()
            {
                RunOnUIThread([&]() { *counts = ViewEventCounts(); });
                finalChanged->Reset();
            }

        private:
            SafeEventRegistrationType(xaml_controls::ScrollViewer, ViewChanging) m_changing = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanging);
            SafeEventRegistrationType(xaml_controls::ScrollViewer, ViewChanged) m_changed = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        };

        void VerifyView(const sh::ViewState& view, double horizontalOffset, double verticalOffset, float zoomFactor, double tolerance = 0.0)
        {
            sh::VerifyNear(horizontalOffset, view.horizontalOffset, L"HorizontalOffset", tolerance);
            sh::VerifyNear(verticalOffset, view.verticalOffset, L"VerticalOffset", tolerance);
            VERIFY_ARE_EQUAL(zoomFactor, view.zoomFactor);
        }

        const std::wstring c_tallScrollViewer = L"<ScrollViewer Width='200' Height='200'><Rectangle Width='100' Height='5000' Fill='Red'/></ScrollViewer>";

        std::wstring TallListView()
        {
            std::wstring markup = L"<ListView Width='200' Height='200'>";
            for (int i = 0; i < 50; ++i)
            {
                markup += L"<ListViewItem Height='100'/>";
            }
            return markup + L"</ListView>";
        }

        // A StackPanel with an element that is or contains a ScrollViewer, a 40 px high sibling below it and an empty panel.
        struct ScrollPage
        {
            xaml_controls::StackPanel^ root = nullptr;
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            xaml_controls::Border^ sibling = nullptr;
            xaml_controls::StackPanel^ otherPanel = nullptr;
        };

        ScrollPage LoadScrollPage(const std::wstring& firstElement)
        {
            const std::wstring markup = L"<StackPanel" + c_ns + L"HorizontalAlignment='Left' VerticalAlignment='Top'>" + firstElement +
                L"<Border x:Name='sibling' Width='200' Height='40' Background='Blue'/><StackPanel x:Name='otherPanel'/></StackPanel>";
            ScrollPage page;
            page.root = sh::LoadContent<xaml_controls::StackPanel>(ref new Platform::String(markup.c_str()));
            if (page.root)
            {
                RunOnUIThread([&]()
                {
                    page.scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(page.root);
                    page.sibling = dynamic_cast<xaml_controls::Border^>(page.root->FindName(L"sibling"));
                    page.otherPanel = dynamic_cast<xaml_controls::StackPanel^>(page.root->FindName(L"otherPanel"));
                });
            }
            VERIFY_IS_NOT_NULL(page.scrollViewer);
            return page;
        }

        // Scrolls to 3000 and runs action once in ViewChanged, in the middle of a layout: in the first intermediate event of an animation, or
        // in the only event of a jump. Returns the HRESULT of a WinRT exception that action threw, S_OK otherwise.
        HRESULT ScrollAndRunInViewChanged(xaml_controls::ScrollViewer^ scrollViewer, bool animate, const std::function<void()>& action)
        {
            // ChangeView jumps when Windows animations are off.
            RuntimeEnabledFeatureOverride enableAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
            struct Run { bool started = false; HRESULT hr = S_OK; };
            auto run = std::make_shared<Run>();
            auto finished = std::make_shared<Event>();
            auto changedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
            changedRegistration.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [run, finished, animate, action](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
            {
                // A ScrollViewer that leaves the tree ends its animation, and its final ViewChanged comes while action still runs.
                if (run->started || args->IsIntermediate != animate)
                {
                    return;
                }
                run->started = true;
                try
                {
                    action();
                }
                catch (Platform::Exception^ e)
                {
                    run->hr = e->HResult;
                }
                finished->Set();
            }));
            RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, D(3000), nullptr, !animate); });
            VERIFY_IS_TRUE(finished->WaitForNoThrow(std::chrono::milliseconds(10000)));
            TestServices::WindowHelper->WaitForIdle();
            changedRegistration.Detach();
            return run->hr;
        }

        // The first element left the page, and the layout went on: the sibling moved up into the gap.
        void VerifyFirstElementIsGone(const ScrollPage& page)
        {
            unsigned int count = 0;
            double siblingTop = -1;
            RunOnUIThread([&]()
            {
                count = page.root->Children->Size;
                siblingTop = sh::TopIn(page.sibling, page.root);
            });
            VERIFY_ARE_EQUAL(2u, count);
            sh::VerifyNear(0, siblingTop, L"Top of the sibling");
        }

        // Removes the first element of the page in the ViewChanged event of the ScrollViewer that it is or contains.
        void RemoveFirstElementInViewChanged(const ScrollPage& page, bool animate)
        {
            if (page.scrollViewer)
            {
                const HRESULT hr = ScrollAndRunInViewChanged(page.scrollViewer, animate, [&]() { page.root->Children->RemoveAt(0); });
                VERIFY_ARE_EQUAL(S_OK, hr);
                VerifyFirstElementIsGone(page);
            }
        }

        // Does the same with a Border around content. Only the layout that is going on inside of the Border keeps it alive then.
        void RemoveBorderInViewChanged(const std::wstring& content)
        {
            const auto page = LoadScrollPage(L"<Border>" + content + L"</Border>");
            xaml::FrameworkElement^ child = nullptr;
            RunOnUIThread([&]()
            {
                child = safe_cast<xaml::FrameworkElement^>(safe_cast<xaml_controls::Border^>(page.root->Children->GetAt(0))->Child);
                VERIFY_IS_NOT_NULL(child->Parent);
            });
            RemoveFirstElementInViewChanged(page, true /*animate*/);

            // The Border stays the parent of its child for as long as it lives.
            RunOnUIThread([&]() { VERIFY_IS_NULL(child->Parent); });
        }
    }

    bool ScrollViewerViewChangeContractIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerViewChangeContractIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateChangeViewArgumentValidationAndZoomClamping()
    {
        TestCleanupWrapper cleanup;
        auto scrollViewer = LoadScrollViewer(400, 400);
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }
        RunOnUIThread([&]() { scrollViewer->MinZoomFactor = 0.5f; scrollViewer->MaxZoomFactor = 4.0f; });
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(50), D(60), F(2.0f), true));
        VerifyView(sh::ReadView(scrollViewer), 50, 60, 2.0f);

        ViewEventRecorder recorder(scrollViewer);
        bool noTargetResult = true;
        bool noTargetAnimatedResult = true;
        RunOnUIThread([&]()
        {
            noTargetResult = scrollViewer->ChangeView(nullptr, nullptr, nullptr, true);
            noTargetAnimatedResult = scrollViewer->ChangeView(nullptr, nullptr, nullptr);
        });
        VERIFY_IS_FALSE(noTargetResult);
        VERIFY_IS_FALSE(noTargetAnimatedResult);

        // NaN/infinite targets are rejected before any view change.
        struct InvalidCase { const wchar_t* name; Platform::IBox<double>^ h; Platform::IBox<double>^ v; Platform::IBox<float>^ z; };
        const InvalidCase invalidCases[] =
        {
            { L"zoom NaN", nullptr, nullptr, F(c_nan) },
            { L"zoom +Inf", nullptr, nullptr, F(static_cast<float>(c_inf)) },
            { L"horizontal +Inf", D(c_inf), nullptr, nullptr },
            { L"vertical NaN", nullptr, D(static_cast<double>(c_nan)), nullptr },
            { L"vertical -Inf", nullptr, D(-c_inf), F(1.0f) },
        };
        for (const auto& invalidCase : invalidCases)
        {
            LOG_OUTPUT(L"ChangeView with %s.", invalidCase.name);
            const HRESULT hr = TryOnUIThread([&]() { scrollViewer->ChangeView(invalidCase.h, invalidCase.v, invalidCase.z, true); });
            VERIFY_ARE_EQUAL(E_INVALIDARG, hr);
        }
        TestServices::WindowHelper->WaitForIdle();
        VerifyView(sh::ReadView(scrollViewer), 50, 60, 2.0f);
        const auto counts = recorder.Read();
        VERIFY_ARE_EQUAL(0, counts.changing);
        VERIFY_ARE_EQUAL(0, counts.final + counts.intermediate);

        // ChangeView clamps the requested zoom factor to the bounds.
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, nullptr, nullptr, F(0.2f), true));
        VERIFY_ARE_EQUAL(0.5f, sh::ReadView(scrollViewer).zoomFactor);
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, nullptr, nullptr, F(9.0f), true));
        VERIFY_ARE_EQUAL(4.0f, sh::ReadView(scrollViewer).zoomFactor);
        // 6 (between Max and 2*Max) clamps to 4 too, and the offset clamps to the range at zoom 4: 400*4 - 200 = 1400.
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(0), D(0), F(2.0f), true));
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(1500), nullptr, F(6.0f), true));
        VerifyView(sh::ReadView(scrollViewer), 1400, 0, 4.0f, 0.5);

        // ZoomToFactor clamps too, and a later in-range request still applies.
        // ZoomToFactor(NaN) is not exercised: ScrollViewer::OnZoomFactorPropertyChanged rejects NaN and restores the old value,
        // but that restore calls OnZoomFactorChanged with the rejected NaN as the old zoom factor, and ChangeViewInternal asserts
        // (and on free builds divides by) a positive old zoom factor, which terminates the test host on checked builds. Once fixed,
        // assert that ZoomToFactor(NaN) leaves ZoomFactor unchanged.
        const float zoomRequests[] = { 0.2f, 9.0f, 2.0f };
        const float expectedZooms[] = { 0.5f, 4.0f, 2.0f };
        for (int i = 0; i < 3; ++i)
        {
            const HRESULT hr = TryOnUIThread([&]() { scrollViewer->ZoomToFactor(zoomRequests[i]); });
            VERIFY_SUCCEEDED(hr);
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(expectedZooms[i], sh::ReadView(scrollViewer).zoomFactor);
        }
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateZoomFactorBoundsCoercion()
    {
        TestCleanupWrapper cleanup;
        auto scrollViewer = LoadScrollViewer(400, 400);
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        using SV = xaml_controls::ScrollViewer;
        struct Step { const wchar_t* name; std::function<void(SV^)> action; HRESULT hr; float min; float max; float zoom; };
        // Coercion keeps Min <= ZoomFactor <= Max and restores the last requested Max/ZoomFactor (3) once the range allows it.
        const Step steps[] =
        {
            { L"ZoomToFactor(3)", [](SV^ sv) { sv->ZoomToFactor(3.0f); }, S_OK, 0.1f, 10.0f, 3.0f },
            { L"Max=2", [](SV^ sv) { sv->MaxZoomFactor = 2.0f; }, S_OK, 0.1f, 2.0f, 2.0f },
            { L"Max=10", [](SV^ sv) { sv->MaxZoomFactor = 10.0f; }, S_OK, 0.1f, 10.0f, 3.0f },
            { L"Max=2", [](SV^ sv) { sv->MaxZoomFactor = 2.0f; }, S_OK, 0.1f, 2.0f, 2.0f },
            { L"Min=2.5", [](SV^ sv) { sv->MinZoomFactor = 2.5f; }, S_OK, 2.5f, 2.5f, 2.5f },
            { L"Min=5", [](SV^ sv) { sv->MinZoomFactor = 5.0f; }, S_OK, 5.0f, 5.0f, 5.0f },
            { L"Min=1", [](SV^ sv) { sv->MinZoomFactor = 1.0f; }, S_OK, 1.0f, 2.0f, 2.0f },
            { L"Min=NaN", [](SV^ sv) { sv->MinZoomFactor = c_nan; }, E_INVALIDARG, 1.0f, 2.0f, 2.0f },
            { L"Min=0.05", [](SV^ sv) { sv->MinZoomFactor = 0.05f; }, E_INVALIDARG, 1.0f, 2.0f, 2.0f },
            { L"Max=NaN", [](SV^ sv) { sv->MaxZoomFactor = c_nan; }, E_INVALIDARG, 1.0f, 2.0f, 2.0f },
            { L"Max=0.05", [](SV^ sv) { sv->MaxZoomFactor = 0.05f; }, E_INVALIDARG, 1.0f, 2.0f, 2.0f },
            { L"Min=0.1", [](SV^ sv) { sv->MinZoomFactor = 0.1f; }, S_OK, 0.1f, 2.0f, 2.0f },
            { L"Max=0.1", [](SV^ sv) { sv->MaxZoomFactor = 0.1f; }, S_OK, 0.1f, 0.1f, 0.1f },
            { L"Max=4", [](SV^ sv) { sv->MaxZoomFactor = 4.0f; }, S_OK, 0.1f, 4.0f, 3.0f },
        };
        for (const auto& step : steps)
        {
            const HRESULT hr = TryOnUIThread([&]() { step.action(scrollViewer); });
            TestServices::WindowHelper->WaitForIdle();
            float min = 0, max = 0, zoom = 0;
            RunOnUIThread([&]() { min = scrollViewer->MinZoomFactor; max = scrollViewer->MaxZoomFactor; zoom = scrollViewer->ZoomFactor; });
            LOG_OUTPUT(L"%s: hr=0x%08x Min=%f Max=%f Zoom=%f.", step.name, hr, min, max, zoom);
            VERIFY_ARE_EQUAL(step.hr, hr);
            VERIFY_ARE_EQUAL(step.min, min);
            VERIFY_ARE_EQUAL(step.max, max);
            VERIFY_ARE_EQUAL(step.zoom, zoom);
        }

        // ScrollViewer reads its zoom bounds from FLOAT or DOUBLE boxes: a boxed double 0.75 is accepted as that value,
        // and a boxed double NaN is rejected like a float NaN without changing the bounds or the zoom.
        struct BoxedStep { double value; HRESULT hr; float min; };
        const BoxedStep boxedSteps[] = { { 0.75, S_OK, 0.75f }, { c_nan, E_INVALIDARG, 0.75f } };
        for (const auto& boxed : boxedSteps)
        {
            const HRESULT hr = TryOnUIThread([&]()
            {
                scrollViewer->SetValue(SV::MinZoomFactorProperty, wf::PropertyValue::CreateDouble(boxed.value));
            });
            float min = 0, max = 0, zoom = 0;
            RunOnUIThread([&]() { min = scrollViewer->MinZoomFactor; max = scrollViewer->MaxZoomFactor; zoom = scrollViewer->ZoomFactor; });
            LOG_OUTPUT(L"Boxed double MinZoomFactor %f: hr=0x%08x Min=%f Max=%f Zoom=%f.", boxed.value, hr, min, max, zoom);
            VERIFY_ARE_EQUAL(boxed.hr, hr);
            VERIFY_ARE_EQUAL(boxed.min, min);
            VERIFY_ARE_EQUAL(4.0f, max);
            VERIFY_ARE_EQUAL(3.0f, zoom);
        }
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateEmptyTemplateScrollApisAreNoOps()
    {
        TestCleanupWrapper cleanup;
        const std::wstring markup = L"<Grid" + c_ns + L"Background='White'>"
            L"<ScrollViewer x:Name='empty' HorizontalAlignment='Left' VerticalAlignment='Top' HorizontalScrollBarVisibility='Auto'>"
            L"<ScrollViewer.Template><ControlTemplate TargetType='ScrollViewer'/></ScrollViewer.Template></ScrollViewer>"
            L"<Grid x:Name='host' Width='200' Height='200' Margin='50,50,0,0' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<ScrollViewer x:Name='noPresenter' HorizontalScrollBarVisibility='Auto'><ScrollViewer.Template><ControlTemplate TargetType='ScrollViewer'>"
            L"<Border Background='Transparent'><ContentPresenter Content='{TemplateBinding Content}'/></Border></ControlTemplate></ScrollViewer.Template>"
            L"<Rectangle x:Name='wheelTarget' Width='400' Height='400' Fill='Blue'/></ScrollViewer></Grid></Grid>";
        auto root = sh::LoadContent<xaml_controls::Grid>(ref new Platform::String(markup.c_str()));
        VERIFY_IS_NOT_NULL(root);
        if (!root)
        {
            return;
        }

        xaml_controls::ScrollViewer^ empty = nullptr;
        xaml_controls::ScrollViewer^ noPresenter = nullptr;
        xaml_controls::Grid^ host = nullptr;
        Platform::Object^ wheelTarget = nullptr;
        RunOnUIThread([&]()
        {
            empty = safe_cast<xaml_controls::ScrollViewer^>(root->FindName(L"empty"));
            noPresenter = safe_cast<xaml_controls::ScrollViewer^>(root->FindName(L"noPresenter"));
            host = safe_cast<xaml_controls::Grid^>(root->FindName(L"host"));
            wheelTarget = root->FindName(L"wheelTarget");
        });
        VERIFY_IS_NOT_NULL(empty);
        VERIFY_IS_NOT_NULL(noPresenter);
        VERIFY_IS_NOT_NULL(host);
        if (!empty || !noPresenter || !host)
        {
            return;
        }

        // Empty template and no content: no visual child, so the ScrollViewer has no scroll info and measures to zero.
        ViewEventRecorder recorder(empty);
        wf::Size desired = {};
        double actualWidth = -1, actualHeight = -1;
        bool changeViewResult = true;
        const HRESULT hr = TryOnUIThread([&]()
        {
            desired = empty->DesiredSize;
            actualWidth = empty->ActualWidth;
            actualHeight = empty->ActualHeight;
            changeViewResult = empty->ChangeView(D(0), D(50), nullptr, true);
            empty->ScrollToHorizontalOffset(50);
            empty->ScrollToVerticalOffset(50);
            empty->InvalidateScrollInfo();
        });
        VERIFY_SUCCEEDED(hr);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0.0f, desired.Width);
        VERIFY_ARE_EQUAL(0.0f, desired.Height);
        VERIFY_ARE_EQUAL(0.0, actualWidth);
        VERIFY_ARE_EQUAL(0.0, actualHeight);
        VERIFY_IS_FALSE(changeViewResult);
        VerifyView(sh::ReadView(empty), 0, 0, 1.0f);
        const auto counts = recorder.Read();
        VERIFY_ARE_EQUAL(0, counts.changing + counts.intermediate + counts.final);

        // Template without a ScrollContentPresenter: the wheel is not handled and bubbles to the parent.
        struct WheelState { int count = 0; Platform::Object^ source = nullptr; };
        auto wheel = std::make_shared<WheelState>();
        auto wheelEvent = std::make_shared<Event>();
        auto wheelRegistration = CreateSafeEventRegistration(xaml_controls::Grid, PointerWheelChanged);
        wheelRegistration.Attach(host, ref new xaml_input::PointerEventHandler([wheel, wheelEvent](Platform::Object^, xaml_input::PointerRoutedEventArgs^ args)
        {
            ++wheel->count;
            wheel->source = args->OriginalSource;
            wheelEvent->Set();
        }));
        sh::EnsureForegroundWindow();
        TestServices::InputHelper->ScrollMouseWheel(noPresenter, -1);
        VERIFY_IS_TRUE(wheelEvent->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        int wheelCount = 0;
        bool fromTarget = false;
        RunOnUIThread([&]()
        {
            wheelCount = wheel->count;
            fromTarget = ControlHelper::AreSameObject(wheel->source, wheelTarget);
        });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(wheelCount, 1);
        VERIFY_IS_TRUE(fromTarget);
        VerifyView(sh::ReadView(noPresenter), 0, 0, 1.0f);
        wheelRegistration.Detach();
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateSubToleranceAnimatedChangeViewJumps()
    {
        TestCleanupWrapper cleanup;
        // ScrollViewer::ChangeViewInternal turns every animated request into a jump when Windows animations are off, which would
        // skip both the sub-tolerance check and the overlapping-request path; force animations on so neither depends on the setting.
        RuntimeEnabledFeatureOverride enableAnimations(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnableGlobalAnimations, true);
        auto scrollViewer = LoadScrollViewer(1000, 1000);
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, D(100), D(100), nullptr, true));
        VerifyView(sh::ReadView(scrollViewer), 100, 100, 1.0f);

        struct Overlap { bool armed = false; bool secondIssued = false; bool secondResult = false; HRESULT secondHr = S_OK; };
        auto overlap = std::make_shared<Overlap>();
        ViewEventRecorder recorder(scrollViewer);
        auto changedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        // Once armed, the first intermediate ViewChanged (animation running) issues a near-identical animated request.
        changedRegistration.Attach(scrollViewer, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
            [overlap](Platform::Object^ sender, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
        {
            if (overlap->armed && args->IsIntermediate && !overlap->secondIssued)
            {
                overlap->secondIssued = true;
                try
                {
                    overlap->secondResult = safe_cast<xaml_controls::ScrollViewer^>(sender)->ChangeView(nullptr, D(500.0004), nullptr, false);
                }
                catch (Platform::Exception^ e)
                {
                    overlap->secondHr = e->HResult;
                }
            }
        }));

        // 0.0004 px away: within the 0.001 rounding tolerance, so the animated request becomes a jump without intermediate views.
        bool jumpResult = false;
        RunOnUIThread([&]() { jumpResult = scrollViewer->ChangeView(D(100.0004), D(100.0004), nullptr, false); });
        VERIFY_IS_TRUE(jumpResult);
        VERIFY_IS_TRUE(recorder.finalChanged->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        auto counts = recorder.Read();
        VERIFY_ARE_EQUAL(0, counts.intermediate);
        // A 0.0001 tolerance separates the requested target from the unchanged (or overridden) view.
        VerifyView(sh::ReadView(scrollViewer), 100.0004, 100.0004, 1.0f, 0.0001);

        // Positive control: a real animated ChangeView produces intermediate views; the overlapping request still lands on its target.
        recorder.Reset();
        RunOnUIThread([&]() { overlap->armed = true; });
        bool animatedResult = false;
        RunOnUIThread([&]() { animatedResult = scrollViewer->ChangeView(nullptr, D(500), nullptr, false); });
        VERIFY_IS_TRUE(animatedResult);
        sh::ViewState view;
        for (int i = 0; i < 50; ++i)
        {
            recorder.finalChanged->WaitForNoThrow(std::chrono::milliseconds(100));
            TestServices::WindowHelper->WaitForIdle();
            view = sh::ReadView(scrollViewer);
            if (std::abs(view.verticalOffset - 500.0004) <= 0.0001)
            {
                break;
            }
        }
        Overlap result;
        RunOnUIThread([&]() { result = *overlap; });
        counts = recorder.Read();
        LOG_OUTPUT(L"Overlap: issued=%d result=%d hr=0x%08x intermediate=%d final=%d.", result.secondIssued, result.secondResult, result.secondHr, counts.intermediate, counts.final);
        VERIFY_IS_TRUE(result.secondIssued);
        VERIFY_ARE_EQUAL(S_OK, result.secondHr);
        VERIFY_IS_TRUE(result.secondResult);
        VERIFY_IS_GREATER_THAN(counts.intermediate, 0);
        VERIFY_IS_GREATER_THAN(counts.final, 0);
        VerifyView(view, 100.0004, 500.0004, 1.0f, 0.0001);
        changedRegistration.Detach();
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateContentAlignmentWhenZoomedOut()
    {
        TestCleanupWrapper cleanup;
        struct AlignmentCase { const wchar_t* sv; const wchar_t* content; float zoom; float left; float top; };
        // Zoomed-out 150x150 content in the 200x200 viewport: far edges stay at the viewport edges; centered content stays centered.
        const AlignmentCase cases[] =
        {
            { L"HorizontalContentAlignment='Right' VerticalContentAlignment='Bottom'", L"HorizontalAlignment='Right' VerticalAlignment='Bottom'", 0.5f, 125.0f, 125.0f },
            { L"HorizontalContentAlignment='Stretch' VerticalContentAlignment='Bottom'", L"HorizontalAlignment='Center' VerticalAlignment='Bottom'", 0.6f, 55.0f, 110.0f },
        };
        for (const auto& alignmentCase : cases)
        {
            auto scrollViewer = LoadScrollViewer(150, 150, alignmentCase.sv, alignmentCase.content);
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (!scrollViewer)
            {
                return;
            }
            xaml::FrameworkElement^ content = nullptr;
            RunOnUIThread([&]()
            {
                scrollViewer->MinZoomFactor = 0.5f;
                content = safe_cast<xaml::FrameworkElement^>(scrollViewer->Content);
            });
            VERIFY_IS_TRUE(sh::ChangeViewAndWait(scrollViewer, nullptr, nullptr, F(alignmentCase.zoom), true));
            VerifyView(sh::ReadView(scrollViewer), 0, 0, alignmentCase.zoom);
            const auto bounds = sh::BoundsIn(content, scrollViewer);
            const float size = 150.0f * alignmentCase.zoom;
            sh::VerifyNear(size, bounds.Width, L"width", 1.0);
            sh::VerifyNear(size, bounds.Height, L"height", 1.0);
            sh::VerifyNear(alignmentCase.left, bounds.X, L"left", 1.0);
            sh::VerifyNear(alignmentCase.top, bounds.Y, L"top", 1.0);
        }
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateLogicalScrollingZoomKeepsLogicalOffsets()
    {
        TestCleanupWrapper cleanup;
        // 50 items of 100x100 in a ListBox whose VirtualizingStackPanel scrolls in items (logical units).
        auto loadList = [](const wchar_t* listAttributes, const wchar_t* panelAttributes, int count = 50) -> xaml_controls::ScrollViewer^
        {
            const std::wstring markup = L"<ListBox" + c_ns + L"Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top' ScrollViewer.ZoomMode='Enabled' " +
                listAttributes + L"><ListBox.ItemsPanel><ItemsPanelTemplate><VirtualizingStackPanel " + panelAttributes +
                L"/></ItemsPanelTemplate></ListBox.ItemsPanel><ListBox.ItemTemplate><DataTemplate><Border Width='100' Height='100' Background='Red'/>"
                L"</DataTemplate></ListBox.ItemTemplate></ListBox>";
            auto list = sh::LoadContent<xaml_controls::ListBox>(ref new Platform::String(markup.c_str()));
            if (!list)
            {
                return nullptr;
            }
            RunOnUIThread([&]()
            {
                auto items = ref new Platform::Collections::Vector<Platform::Object^>();
                for (int i = 0; i < count; ++i)
                {
                    items->Append(i);
                }
                list->ItemsSource = items;
            });
            TestServices::WindowHelper->WaitForIdle();
            xaml_controls::ScrollViewer^ scrollViewer = nullptr;
            RunOnUIThread([&]() { scrollViewer = dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(list, L"ScrollViewer")); });
            return scrollViewer;
        };
        // Test thread: bounds of the list's container at index in the ScrollViewer (verifies it is realized).
        auto containerBounds = [](xaml_controls::ScrollViewer^ scrollViewer, int index)
        {
            xaml::FrameworkElement^ container = nullptr;
            RunOnUIThread([&]()
            {
                auto list = dynamic_cast<xaml_controls::ListBox^>(TestServices::WindowHelper->WindowContent);
                container = list ? dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(index)) : nullptr;
            });
            VERIFY_IS_NOT_NULL(container);
            return sh::BoundsIn(container, scrollViewer);
        };

        // Horizontal logical panel: a zoom change keeps the logical HorizontalOffset (item 5) and the item-count extent.
        auto horizontal = loadList(L"ScrollViewer.HorizontalScrollBarVisibility='Auto' ScrollViewer.HorizontalScrollMode='Enabled' ScrollViewer.VerticalScrollBarVisibility='Disabled'", L"Orientation='Horizontal'");
        VERIFY_IS_NOT_NULL(horizontal);
        if (!horizontal)
        {
            return;
        }
        RunOnUIThread([&]() { horizontal->ScrollToHorizontalOffset(5); });
        TestServices::WindowHelper->WaitForIdle();
        VerifyView(sh::ReadView(horizontal), 5, 0, 1.0f);
        const auto item5Before = containerBounds(horizontal, 5);
        double extentBefore = 0, extentAfter = 0;
        RunOnUIThread([&]()
        {
            extentBefore = horizontal->ExtentWidth;
            horizontal->ZoomToFactor(2.0f);
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { extentAfter = horizontal->ExtentWidth; });
        VerifyView(sh::ReadView(horizontal), 5, 0, 2.0f);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(extentBefore, 50.0);
        VERIFY_IS_LESS_THAN(extentBefore, 100.0);
        VERIFY_ARE_EQUAL(extentBefore, extentAfter);
        const auto item5After = containerBounds(horizontal, 5);
        // The visible content agrees: the leading edge stays at the same content point, so content positions and sizes double.
        VERIFY_IS_GREATER_THAN(item5Before.X, 100.0f);
        sh::VerifyNear(2.0 * item5Before.X, item5After.X, L"item 5 left after", 1.0);
        sh::VerifyNear(2.0 * item5Before.Width, item5After.Width, L"item 5 width after", 1.0);

        // Vertical logical panel: ChangeView with a logical offset and a zoom factor applies both without DManip.
        auto vertical = loadList(L"", L"");
        VERIFY_IS_NOT_NULL(vertical);
        if (!vertical)
        {
            return;
        }
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(vertical, nullptr, D(7.0), F(1.5f), true));
        VerifyView(sh::ReadView(vertical), 0, 7, 1.5f);

        // Zoomed-out logical content smaller than the viewport follows the ScrollViewer's content alignments (the items
        // presenter, not the content element, is the scroll info): Right/Bottom keep the items off the near edges.
        auto aligned = loadList(L"", L"", 2);
        VERIFY_IS_NOT_NULL(aligned);
        if (!aligned)
        {
            return;
        }
        double alignedExtentHeight = -1, alignedWidth = 0, alignedHeight = 0;
        RunOnUIThread([&]()
        {
            aligned->MinZoomFactor = 0.5f;
            aligned->HorizontalContentAlignment = xaml::HorizontalAlignment::Right;
            aligned->VerticalContentAlignment = xaml::VerticalAlignment::Bottom;
            alignedExtentHeight = aligned->ExtentHeight;
            alignedWidth = aligned->ActualWidth;
            alignedHeight = aligned->ActualHeight;
        });
        VERIFY_IS_LESS_THAN(alignedExtentHeight, 10.0);
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(aligned, nullptr, nullptr, F(0.5f), true));
        VERIFY_ARE_EQUAL(0.5f, sh::ReadView(aligned).zoomFactor);
        const auto first = containerBounds(aligned, 0);
        LOG_OUTPUT(L"Zoomed-out first item at (%.1f, %.1f) size %.1fx%.1f.", first.X, first.Y, first.Width, first.Height);
        // The (stretched) items' right edge and the second item's bottom edge sit on the viewport's far edges.
        sh::VerifyNear(alignedWidth, first.X + first.Width, L"right", 1.0);
        sh::VerifyNear(alignedHeight, first.Y + 2 * first.Height, L"bottom", 1.0);
        VERIFY_IS_GREATER_THAN(first.X, 100.0f);
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateScrollViewerRemovedInIntermediateViewChanged()
    {
        TestCleanupWrapper cleanup;
        RemoveFirstElementInViewChanged(LoadScrollPage(c_tallScrollViewer), true /*animate*/);
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateScrollViewerRemovedInViewChangedOfJump()
    {
        TestCleanupWrapper cleanup;
        RemoveFirstElementInViewChanged(LoadScrollPage(c_tallScrollViewer), false /*animate*/);
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateListViewRemovedInViewChanged()
    {
        TestCleanupWrapper cleanup;
        RemoveFirstElementInViewChanged(LoadScrollPage(TallListView()), true /*animate*/);
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateBorderAroundScrollViewerRemovedInViewChanged()
    {
        TestCleanupWrapper cleanup;
        RemoveBorderInViewChanged(c_tallScrollViewer);
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateBorderAroundListViewRemovedInViewChanged()
    {
        TestCleanupWrapper cleanup;
        RemoveBorderInViewChanged(TallListView());
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateScrollViewerMovedToOtherPanelInViewChanged()
    {
        TestCleanupWrapper cleanup;
        auto page = LoadScrollPage(c_tallScrollViewer);
        if (!page.scrollViewer)
        {
            return;
        }
        double offsetWhenMoved = -1;
        const HRESULT hr = ScrollAndRunInViewChanged(page.scrollViewer, true /*animate*/, [&]()
        {
            offsetWhenMoved = page.scrollViewer->VerticalOffset;
            page.root->Children->RemoveAt(0);
            page.otherPanel->Children->Append(page.scrollViewer);
        });
        VERIFY_ARE_EQUAL(S_OK, hr);
        VerifyFirstElementIsGone(page);

        // It is laid out in its new place below the sibling, shows the same part of its content and scrolls.
        const auto bounds = sh::BoundsIn(page.scrollViewer, page.root);
        sh::VerifyNear(40, bounds.Y, L"Top of the ScrollViewer");
        sh::VerifyNear(200, bounds.Height, L"Height of the ScrollViewer");
        sh::VerifyNear(offsetWhenMoved, sh::ReadView(page.scrollViewer).verticalOffset, L"VerticalOffset after the move", 1.0);
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(page.scrollViewer, nullptr, D(1000), nullptr, true));
        VerifyView(sh::ReadView(page.scrollViewer), 0, 1000, 1.0f);
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateScrollViewerPutBackInViewChangedFailsWithError()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        auto page = LoadScrollPage(c_tallScrollViewer);
        if (!page.scrollViewer)
        {
            return;
        }
        // The panel is in the middle of its layout and takes no new children. The app gets an error for that and goes on.
        const HRESULT hr = ScrollAndRunInViewChanged(page.scrollViewer, true /*animate*/, [&]()
        {
            page.root->Children->RemoveAt(0);
            page.root->Children->InsertAt(0, page.scrollViewer);
        });
        VERIFY_ARE_EQUAL(static_cast<HRESULT>(E_NER_INVALID_OPERATION), hr);
        VerifyFirstElementIsGone(page);

        // Outside of the layout the ScrollViewer comes back and scrolls.
        RunOnUIThread([&]() { page.root->Children->InsertAt(0, page.scrollViewer); });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(sh::ChangeViewAndWait(page.scrollViewer, nullptr, D(1000), nullptr, true));
        VerifyView(sh::ReadView(page.scrollViewer), 0, 1000, 1.0f);
    }

    void ScrollViewerViewChangeContractIntegrationTests::ValidateOtherElementRemovedInViewChanged()
    {
        TestCleanupWrapper cleanup;
        auto page = LoadScrollPage(c_tallScrollViewer);
        if (!page.scrollViewer)
        {
            return;
        }
        ViewEventRecorder recorder(page.scrollViewer);
        const HRESULT hr = ScrollAndRunInViewChanged(page.scrollViewer, true /*animate*/, [&]() { page.root->Children->RemoveAt(1); });
        VERIFY_ARE_EQUAL(S_OK, hr);
        bool isSiblingGone = false;
        RunOnUIThread([&]() { isSiblingGone = xaml_media::VisualTreeHelper::GetParent(page.sibling) == nullptr; });
        VERIFY_IS_TRUE(isSiblingGone);

        // The ScrollViewer stays, and its animation goes on to the end.
        VERIFY_IS_TRUE(recorder.finalChanged->WaitForNoThrow(std::chrono::milliseconds(10000)));
        TestServices::WindowHelper->WaitForIdle();
        sh::VerifyNear(3000, sh::ReadView(page.scrollViewer).verticalOffset, L"VerticalOffset at the end", 1.0);
    }

} } } } } }
