// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ScrollViewerHeaderReassignmentIntegrationTests.h"

#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <ScrollingCoverageTestHelpers.h>
#include <cmath>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    namespace
    {
        const wchar_t c_xmlns[] = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' ";
        // Headers require Left/Top aligned content.
        const wchar_t c_content[] = L"<Rectangle Width='600' Height='600' HorizontalAlignment='Left' VerticalAlignment='Top'/>";

        xaml::UIElement^ MakeHeader(double width, double height)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            return border;
        }

        using Headers = std::vector<xaml::UIElement^>;

        // The ScrollContentPresenter lays headers out at top-left (0,0), top (max(top-left width, left width), 0) and
        // left (0, max(top-left height, top height)), and the content at both maxima: (40,0)/(0,30) for the first
        // set below, (60,0)/(0,45) for the alternate set. Call on the UI thread.
        Headers MakeHeaders(bool alternate)
        {
            return alternate ? Headers{ MakeHeader(60, 25), MakeHeader(150, 45), MakeHeader(55, 100) } : Headers{ MakeHeader(40, 30), MakeHeader(200, 30), MakeHeader(40, 200) };
        }


        void VerifyPoint(wf::Point expected, wf::Point actual, const wchar_t* what, int index = -1)
        {
            VERIFY_IS_TRUE(std::abs(expected.X - actual.X) <= 0.5 && std::abs(expected.Y - actual.Y) <= 0.5,
                WEX::Common::String().Format(L"%s[%d]: expected (%.2f, %.2f), actual (%.2f, %.2f)", what, index, expected.X, expected.Y, actual.X, actual.Y));
        }

        // Headers made by MakeHeaders(alternate) are laid out in their slots of 'scrollViewer', or have no parent
        // when 'scrollViewer' is null.
        void VerifyHeaders(const Headers& headers, bool alternate, xaml_controls::ScrollViewer^ scrollViewer)
        {
            std::vector<bool> parented;
            std::vector<wf::Point> positions;
            RunOnUIThread([&]()
            {
                for (auto header : headers)
                {
                    parented.push_back(xaml_media::VisualTreeHelper::GetParent(header) != nullptr);
                    positions.push_back(scrollViewer ? PositionIn(header, scrollViewer) : wf::Point(0, 0));
                }
            });
            const wf::Point slots[2][3] = { { { 0, 0 }, { 40, 0 }, { 0, 30 } }, { { 0, 0 }, { 60, 0 }, { 0, 45 } } };
            for (int slot = 0; slot < static_cast<int>(parented.size()); ++slot)
            {
                VERIFY_ARE_EQUAL(scrollViewer != nullptr, static_cast<bool>(parented[slot]));
                if (scrollViewer) VerifyPoint(slots[alternate ? 1 : 0][slot], positions[slot], L"header", slot);
            }
        }

        // Header slots: 0 = TopLeftHeader, 1 = TopHeader, 2 = LeftHeader.
        void SetHeader(xaml_controls::ScrollViewer^ scrollViewer, int slot, xaml::UIElement^ header)
        {
            if (slot == 0) { scrollViewer->TopLeftHeader = header; }
            else if (slot == 1) { scrollViewer->TopHeader = header; }
            else { scrollViewer->LeftHeader = header; }
        }

        xaml::UIElement^ GetHeader(xaml_controls::ScrollViewer^ scrollViewer, int slot)
        {
            return slot == 0 ? scrollViewer->TopLeftHeader : slot == 1 ? scrollViewer->TopHeader : scrollViewer->LeftHeader;
        }


        // 'count' 300x300 ScrollViewers side by side, each over Left/Top aligned 600x600 content.
        std::vector<xaml_controls::ScrollViewer^> LoadScrollViewers(int count, const std::vector<std::wstring>& headers = {})
        {
            std::wstring markup = L"<StackPanel Orientation='Horizontal'" + std::wstring(c_xmlns) + L">";
            for (int i = 0; i < count; ++i)
            {
                markup += L"<ScrollViewer Width='300' Height='300' VerticalAlignment='Top' HorizontalScrollBarVisibility='Auto'>";
                markup += (i < static_cast<int>(headers.size()) ? headers[i] : L"") + c_content + L"</ScrollViewer>";
            }
            markup += L"</StackPanel>";
            std::vector<xaml_controls::ScrollViewer^> scrollViewers;
            auto root = LoadContent<xaml_controls::StackPanel>(ref new Platform::String(markup.c_str()));
            RunOnUIThread([&]()
            {
                for (unsigned int i = 0; root && i < root->Children->Size; ++i)
                {
                    scrollViewers.push_back(safe_cast<xaml_controls::ScrollViewer^>(root->Children->GetAt(i)));
                }
            });
            VERIFY_ARE_EQUAL(static_cast<size_t>(count), scrollViewers.size());
            return scrollViewers;
        }
    }

    bool ScrollViewerHeaderReassignmentIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ScrollViewerHeaderReassignmentIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ScrollViewerHeaderReassignmentIntegrationTests::ReplacingParentedHeadersReleasesOldHeaders()
    {
        TestCleanupWrapper cleanup;
        auto scrollViewers = LoadScrollViewers(2);
        if (scrollViewers.size() != 2) return;
        Headers oldHeaders;
        Headers newHeaders;
        RunOnUIThread([&]()
        {
            oldHeaders = MakeHeaders(false);
            newHeaders = MakeHeaders(true);
            for (int slot = 0; slot < 3; ++slot) SetHeader(scrollViewers[0], slot, oldHeaders[slot]);
        });
        TestServices::WindowHelper->WaitForIdle();
        VerifyHeaders(oldHeaders, false, scrollViewers[0]);

        RunOnUIThread([&]() { for (int slot = 0; slot < 3; ++slot) SetHeader(scrollViewers[0], slot, newHeaders[slot]); });
        TestServices::WindowHelper->WaitForIdle();
        VerifyHeaders(oldHeaders, false, nullptr);
        VerifyHeaders(newHeaders, true, scrollViewers[0]);
        wf::Point content(-1, -1);
        RunOnUIThread([&]() { content = PositionIn(safe_cast<xaml::UIElement^>(scrollViewers[0]->Content), scrollViewers[0]); });
        VerifyPoint(wf::Point(60, 45), content, L"content");

        // The released headers can become the headers of another ScrollViewer.
        HRESULT result = S_OK;
        RunOnUIThread([&]()
        {
            try
            {
                for (int slot = 0; slot < 3; ++slot) SetHeader(scrollViewers[1], slot, oldHeaders[slot]);
            }
            catch (Platform::Exception^ e)
            {
                result = e->HResult;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(S_OK, result);
        VerifyHeaders(oldHeaders, false, scrollViewers[1]);
    }

    void ScrollViewerHeaderReassignmentIntegrationTests::HeaderAssociatedWithAnotherScrollViewerIsRejected()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        auto scrollViewers = LoadScrollViewers(1);
        if (scrollViewers.size() != 1) return;
        auto scrollViewer = scrollViewers[0];
        Headers displayed;
        Headers others;
        xaml_controls::ScrollViewer^ otherOwner = nullptr;
        RunOnUIThread([&]()
        {
            displayed = MakeHeaders(false);
            others = MakeHeaders(true);
            // The other owner is not in the tree (no template), so it keeps its headers associated.
            otherOwner = ref new xaml_controls::ScrollViewer();
            for (int slot = 0; slot < 3; ++slot)
            {
                SetHeader(scrollViewer, slot, displayed[slot]);
                SetHeader(otherOwner, slot, others[slot]);
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        HRESULT results[3] = { S_OK, S_OK, S_OK };
        bool kept[3] = { false, false, false };
        RunOnUIThread([&]()
        {
            for (int slot = 0; slot < 3; ++slot)
            {
                try
                {
                    SetHeader(scrollViewer, slot, others[slot]);
                }
                catch (Platform::Exception^ e)
                {
                    results[slot] = e->HResult;
                }
                kept[slot] = ControlHelper::AreSameObject(GetHeader(scrollViewer, slot), displayed[slot]);
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        for (int slot = 0; slot < 3; ++slot)
        {
            LOG_OUTPUT(L"Slot %d: assignment result 0x%08x.", slot, results[slot]);
            VERIFY_IS_TRUE(FAILED(results[slot]));
            VERIFY_IS_TRUE(kept[slot]);
        }
        VerifyHeaders(displayed, false, scrollViewer);
        VerifyHeaders(others, true, nullptr);

        // Once the other owner releases them, the same assignments succeed.
        HRESULT retry = S_OK;
        RunOnUIThread([&]()
        {
            try
            {
                for (int slot = 0; slot < 3; ++slot)
                {
                    SetHeader(otherOwner, slot, nullptr);
                    SetHeader(scrollViewer, slot, others[slot]);
                }
            }
            catch (Platform::Exception^ e)
            {
                retry = e->HResult;
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(S_OK, retry);
        VerifyHeaders(others, true, scrollViewer);
        VerifyHeaders(displayed, false, nullptr);
    }
    void ScrollViewerHeaderReassignmentIntegrationTests::HeadersRepushedWhenScrollViewerReentersTree()
    {
        TestCleanupWrapper cleanup;
        auto scrollViewers = LoadScrollViewers(1, { L"<ScrollViewer.TopLeftHeader><Border Width='40' Height='30'/></ScrollViewer.TopLeftHeader>"
            L"<ScrollViewer.TopHeader><Border Width='200' Height='30'/></ScrollViewer.TopHeader>"
            L"<ScrollViewer.LeftHeader><Border Width='40' Height='600'/></ScrollViewer.LeftHeader>" });
        if (scrollViewers.size() != 1) return;
        auto scrollViewer = scrollViewers[0];

        // An animated view change creates the manipulation handler and viewport; then the ScrollViewer leaves and
        // re-enters the tree with its headers already parented.
        VERIFY_IS_TRUE(ChangeViewAndWait(scrollViewer, nullptr, ref new Platform::Box<double>(100), nullptr, false));
        xaml::UIElement^ root = nullptr;
        RunOnUIThread([&]()
        {
            root = TestServices::WindowHelper->WindowContent;
            TestServices::WindowHelper->WindowContent = ref new xaml_controls::Border();
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { TestServices::WindowHelper->WindowContent = root; });
        TestServices::WindowHelper->WaitForIdle();

        wf::Point headerBefore, contentBefore, headerAfter, contentAfter;
        auto read = [&](wf::Point& header, wf::Point& content)
        {
            RunOnUIThread([&]()
            {
                header = PositionIn(scrollViewer->TopHeader, scrollViewer);
                content = PositionIn(safe_cast<xaml::UIElement^>(scrollViewer->Content), scrollViewer);
            });
        };
        read(headerBefore, contentBefore);
        const ViewState before = ReadView(scrollViewer);
        VERIFY_IS_TRUE(ChangeViewAndWait(scrollViewer, nullptr, ref new Platform::Box<double>(300), nullptr, false));
        read(headerAfter, contentAfter);
        const ViewState after = ReadView(scrollViewer);
        LOG_OUTPUT(L"Vertical offset %.2f -> %.2f; content Y %.2f -> %.2f.", before.verticalOffset, after.verticalOffset, contentBefore.Y, contentAfter.Y);

        VerifyPoint(wf::Point(40, 0), headerBefore, L"top header after re-entry");
        VERIFY_IS_TRUE(std::abs(300 - after.verticalOffset) <= 0.5);
        VerifyPoint(headerBefore, headerAfter, L"pinned top header");
        VerifyPoint(wf::Point(contentBefore.X, static_cast<float>(contentBefore.Y - (after.verticalOffset - before.verticalOffset))), contentAfter, L"content");
    }

    // A header set on the ScrollViewer only supports Left/Top content alignment. Once DirectManipulation has a viewport
    // for the content, alignment changes are validated as they happen: Right/Bottom are rejected, Left/Top accepted.
    void ScrollViewerHeaderReassignmentIntegrationTests::NearContentAlignmentAcceptedWithHeadersAfterViewportCreated()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrorReporting;
        auto scrollViewers = LoadScrollViewers(3, {
            L"<ScrollViewer.TopLeftHeader><Border Width='40' Height='30'/></ScrollViewer.TopLeftHeader>",
            L"<ScrollViewer.TopHeader><Border Width='150' Height='30'/></ScrollViewer.TopHeader>",
            L"<ScrollViewer.LeftHeader><Border Width='40' Height='150'/></ScrollViewer.LeftHeader>" });
        if (scrollViewers.size() != 3) return;
        for (auto scrollViewer : scrollViewers)
        {
            VERIFY_IS_TRUE(ChangeViewAndWait(scrollViewer, ref new Platform::Box<double>(50), ref new Platform::Box<double>(60), nullptr, false));
        }

        // Per ScrollViewer: Right rejected, Left accepted, Bottom rejected, Top accepted.
        std::vector<std::vector<bool>> threw(3, std::vector<bool>(4, false));
        RunOnUIThread([&]()
        {
            for (int i = 0; i < 3; ++i)
            {
                auto content = safe_cast<xaml::FrameworkElement^>(scrollViewers[i]->Content);
                const std::function<void()> changes[] = {
                    [content]() { content->HorizontalAlignment = xaml::HorizontalAlignment::Right; },
                    [content]() { content->HorizontalAlignment = xaml::HorizontalAlignment::Left; },
                    [content]() { content->VerticalAlignment = xaml::VerticalAlignment::Bottom; },
                    [content]() { content->VerticalAlignment = xaml::VerticalAlignment::Top; } };
                for (int step = 0; step < 4; ++step)
                {
                    try { changes[step](); }
                    catch (Platform::Exception^ e)
                    {
                        LOG_OUTPUT(L"ScrollViewer %d, step %d: 0x%08x.", i, step, e->HResult);
                        threw[i][step] = true;
                    }
                }
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        const wf::Point headerExtents[] = { { 40, 30 }, { 0, 30 }, { 40, 0 } };
        for (int i = 0; i < 3; ++i)
        {
            wf::Point contentPosition(-1, -1);
            bool nearAligned = false;
            RunOnUIThread([&]()
            {
                auto content = safe_cast<xaml::FrameworkElement^>(scrollViewers[i]->Content);
                contentPosition = PositionIn(content, scrollViewers[i]);
                nearAligned = content->HorizontalAlignment == xaml::HorizontalAlignment::Left && content->VerticalAlignment == xaml::VerticalAlignment::Top;
            });
            const ViewState view = ReadView(scrollViewers[i]);
            VERIFY_IS_TRUE(threw[i][0]);
            VERIFY_IS_FALSE(threw[i][1]);
            VERIFY_IS_TRUE(threw[i][2]);
            VERIFY_IS_FALSE(threw[i][3]);
            VERIFY_IS_TRUE(nearAligned);
            VERIFY_IS_TRUE(std::abs(50 - view.horizontalOffset) <= 0.5 && std::abs(60 - view.verticalOffset) <= 0.5);
            VerifyPoint(wf::Point(headerExtents[i].X - 50, headerExtents[i].Y - 60), contentPosition, L"content", i);
        }
    }

    // 300x300 ScrollViewer with a 40 px top header and a 40 px left header over 20 buttons of 60 px: buttons 0-3
    // are fully visible below the top header, button 5 starts below the viewport.
    void ScrollViewerHeaderReassignmentIntegrationTests::GamepadPageNavigationRespectsHeaderObstruction()
    {
        TestCleanupWrapper cleanup;
        EnsureForegroundWindow();
        auto root = LoadContent<xaml_controls::Grid>(ref new Platform::String((L"<Grid" + std::wstring(c_xmlns) +
            L"><ScrollViewer Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top'>"
            L"<ScrollViewer.TopHeader><Border Width='200' Height='40'/></ScrollViewer.TopHeader>"
            L"<ScrollViewer.LeftHeader><Border Width='40' Height='1200'/></ScrollViewer.LeftHeader>"
            L"<StackPanel HorizontalAlignment='Left' VerticalAlignment='Top'/></ScrollViewer></Grid>").c_str()));
        VERIFY_IS_NOT_NULL(root);
        if (!root) return;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_controls::StackPanel^ panel = nullptr;
        RunOnUIThread([&]()
        {
            scrollViewer = safe_cast<xaml_controls::ScrollViewer^>(root->Children->GetAt(0));
            panel = safe_cast<xaml_controls::StackPanel^>(scrollViewer->Content);
            for (int i = 0; i < 20; ++i)
            {
                auto button = ref new xaml_controls::Button();
                button->Width = 200;
                button->Height = 60;
                button->Content = i;
                panel->Children->Append(button);
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { safe_cast<xaml_controls::Button^>(panel->Children->GetAt(0))->Focus(xaml::FocusState::Keyboard); });
        TestServices::WindowHelper->WaitForIdle();

        auto focusedIndex = [&]()
        {
            unsigned int index = 100;
            auto focused = dynamic_cast<xaml::UIElement^>(xaml_input::FocusManager::GetFocusedElement(root->XamlRoot));
            return focused && panel->Children->IndexOf(focused, &index) ? static_cast<int>(index) : -1;
        };
        int initialFocus = -1;
        RunOnUIThread([&]() { initialFocus = focusedIndex(); });
        VERIFY_ARE_EQUAL(0, initialFocus);

        auto viewChanged = std::make_shared<Event>();
        auto viewChangedRegistration = CreateSafeEventRegistration(xaml_controls::ScrollViewer, ViewChanged);
        auto attach = [&](xaml_controls::ScrollViewer^ target)
        {
            viewChangedRegistration.Attach(target, ref new wf::EventHandler<xaml_controls::ScrollViewerViewChangedEventArgs^>(
                [viewChanged](Platform::Object^, xaml_controls::ScrollViewerViewChangedEventArgs^ args)
                {
                    if (!args->IsIntermediate) viewChanged->Set();
                }));
        };
        RunOnUIThread([&]() { attach(scrollViewer); });
        TestServices::KeyboardHelper->GamepadRightTrigger();
        VERIFY_IS_TRUE(viewChanged->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();

        int finalFocus = -1;
        double top = -1;
        RunOnUIThread([&]()
        {
            viewChangedRegistration.Detach();
            finalFocus = focusedIndex();
            if (finalFocus >= 0)
            {
                top = PositionIn(safe_cast<xaml::UIElement^>(panel->Children->GetAt(finalFocus)), scrollViewer).Y;
            }
        });
        const ViewState view = ReadView(scrollViewer);
        LOG_OUTPUT(L"Vertical offset %.2f, focused button %d at %.2f.", view.verticalOffset, finalFocus, top);
        // One page is the unobstructed viewport height: 300 - 40 px top header.
        VerifyNear(260.0, view.verticalOffset, L"page down offset");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(finalFocus, 5);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(top, 39.5);
        VERIFY_IS_LESS_THAN_OR_EQUAL(top + 60, 300.5);

        // Paging right beside a 40 px left header, without focus candidates, moves by 300 - 40.
        auto wide = LoadContent<xaml_controls::ScrollViewer>(ref new Platform::String((L"<ScrollViewer" + std::wstring(c_xmlns) +
            L"Width='300' Height='300' HorizontalAlignment='Left' VerticalAlignment='Top' IsTabStop='True' HorizontalScrollBarVisibility='Auto'>"
            L"<ScrollViewer.LeftHeader><Border Width='40' Height='300'/></ScrollViewer.LeftHeader>"
            L"<Rectangle Width='1200' Height='200' HorizontalAlignment='Left' VerticalAlignment='Top'/></ScrollViewer>").c_str()));
        VERIFY_IS_NOT_NULL(wide);
        if (!wide) return;
        viewChanged->Reset();
        RunOnUIThread([&]()
        {
            attach(wide);
            wide->Focus(xaml::FocusState::Keyboard);
        });
        TestServices::WindowHelper->WaitForIdle();
        TestServices::KeyboardHelper->GamepadRightShoulder();
        VERIFY_IS_TRUE(viewChanged->WaitForNoThrow(std::chrono::milliseconds(5000)));
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]() { viewChangedRegistration.Detach(); });
        const ViewState wideView = ReadView(wide);
        VerifyNear(260.0, wideView.horizontalOffset, L"page right offset");
        VERIFY_ARE_EQUAL(0.0, wideView.verticalOffset);
    }

} } } } } }