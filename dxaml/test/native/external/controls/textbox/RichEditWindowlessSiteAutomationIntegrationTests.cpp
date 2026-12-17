// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichEditWindowlessSiteAutomationIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <AutomationClient\AutomationGenericTests.h>
#include <UIAutomationHelper.h>

#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    namespace
    {
        const wchar_t c_textBoxId[] = L"WindowlessSiteTextBox";

        struct WindowlessChildReadings
        {
            bool textBoxFound = false;
            bool childFound = false;
            bool childIsDistinct = false;
            RECT textBoxRect = {};
            RECT childRect = {};
            BOOL textBoxOffscreen = FALSE;
            BOOL childOffscreen = FALSE;
            bool rangeRectsQueried = false;
            std::vector<double> rangeRects;
        };

        void LogReadings(const wchar_t* phase, const WindowlessChildReadings& r)
        {
            LOG_OUTPUT(L"%s: textBox %d [%d,%d,%d,%d] off=%d; child %d distinct=%d [%d,%d,%d,%d] off=%d; range queried %d, doubles %d",
                phase, r.textBoxFound, r.textBoxRect.left, r.textBoxRect.top, r.textBoxRect.right, r.textBoxRect.bottom, r.textBoxOffscreen,
                r.childFound, r.childIsDistinct, r.childRect.left, r.childRect.top, r.childRect.right, r.childRect.bottom,
                r.childOffscreen, r.rangeRectsQueried, static_cast<int>(r.rangeRects.size()));
            for (size_t i = 0; i + 3 < r.rangeRects.size(); i += 4)
            {
                LOG_OUTPUT(L"  range rect [%f,%f %fx%f]", r.rangeRects[i], r.rangeRects[i + 1], r.rangeRects[i + 2], r.rangeRects[i + 3]);
            }
        }

        // Reads the TextBox's UIA element and its first raw-view child (the windowless RichEdit provider).
        WindowlessChildReadings ReadWindowlessChild()
        {
            WindowlessChildReadings r;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&r]()
            {
                AutomationClient::UIAElementInfo info{};
                info.m_Name = c_textBoxId;
                info.m_AutomationID = c_textBoxId;
                info.m_cType = UIA_EditControlTypeId;
                auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromInfoId(info);

                wrl::ComPtr<IUIAutomation> automation;
                wrl::ComPtr<IUIAutomationElement> textBox;
                manager->GetAutomation(&automation);
                manager->GetCurrentUIAutomationElement(&textBox);
                if (!automation || !textBox)
                {
                    return;
                }
                r.textBoxFound = true;
                LogThrow_IfFailed(textBox->get_CurrentBoundingRectangle(&r.textBoxRect));
                LogThrow_IfFailed(textBox->get_CurrentIsOffscreen(&r.textBoxOffscreen));

                wrl::ComPtr<IUIAutomationTreeWalker> walker;
                wrl::ComPtr<IUIAutomationElement> child;
                LogThrow_IfFailed(automation->get_RawViewWalker(&walker));
                LogThrow_IfFailed(walker->GetFirstChildElement(textBox.Get(), &child));
                if (child)
                {
                    r.childFound = true;
                    BOOL same = TRUE;
                    LogThrow_IfFailed(automation->CompareElements(textBox.Get(), child.Get(), &same));
                    r.childIsDistinct = !same;
                    LogThrow_IfFailed(child->get_CurrentBoundingRectangle(&r.childRect));
                    LogThrow_IfFailed(child->get_CurrentIsOffscreen(&r.childOffscreen));
                }

                wrl::ComPtr<IUIAutomationTextPattern> textPattern;
                wrl::ComPtr<IUIAutomationTextRange> documentRange;
                SAFEARRAY* rects = nullptr;
                if (SUCCEEDED(textBox->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&textPattern))) && textPattern
                    && SUCCEEDED(textPattern->get_DocumentRange(&documentRange)) && documentRange
                    && SUCCEEDED(documentRange->GetBoundingRectangles(&rects)))
                {
                    r.rangeRectsQueried = true;
                }
                if (rects)
                {
                    LONG lower = 0;
                    LONG upper = -1;
                    if (SUCCEEDED(SafeArrayGetLBound(rects, 1, &lower)) && SUCCEEDED(SafeArrayGetUBound(rects, 1, &upper)))
                    {
                        for (LONG i = lower; i <= upper; ++i)
                        {
                            double value = 0;
                            if (SUCCEEDED(SafeArrayGetElement(rects, &i, &value)))
                            {
                                r.rangeRects.push_back(value);
                            }
                        }
                    }
                    SafeArrayDestroy(rects);
                }
            });
            return r;
        }

        bool AreEqual(const RECT& first, const RECT& second)
        {
            return first.left == second.left && first.top == second.top && first.right == second.right && first.bottom == second.bottom;
        }

        // Range rectangles are (left, top, width, height) quadruples in screen coordinates.
        bool RangeRectsInside(const std::vector<double>& rects, const RECT& outer)
        {
            for (size_t i = 0; i + 3 < rects.size(); i += 4)
            {
                if (rects[i + 2] <= 0 || rects[i + 3] <= 0 || rects[i] < outer.left || rects[i + 1] < outer.top
                    || rects[i] + rects[i + 2] > outer.right || rects[i + 1] + rects[i + 3] > outer.bottom)
                {
                    return false;
                }
            }
            return true;
        }
    }

    bool RichEditWindowlessSiteAutomationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichEditWindowlessSiteAutomationIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichEditWindowlessSiteAutomationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RichEditWindowlessSiteAutomationIntegrationTests::VerifyWindowlessTextChildBoundsAndOffscreenFollowTextBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        auto release = wil::scope_exit([&scrollViewer]()
        {
            try
            {
                RunOnUIThread([&scrollViewer]()
                {
                    TestServices::WindowHelper->WindowContent = nullptr;
                    scrollViewer = nullptr;
                });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Cleanup: releasing the scene failed.");
            }
        });

        RunOnUIThread([&]()
        {
            auto textBox = ref new xaml_controls::TextBox();
            textBox->Text = L"Hello world";
            textBox->Width = 240;
            textBox->Height = 60;
            textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBox->Margin = xaml::ThicknessHelper::FromLengths(17, 23, 0, 0);
            xaml_automation::AutomationProperties::SetAutomationId(textBox, ref new Platform::String(c_textBoxId));
            xaml_automation::AutomationProperties::SetName(textBox, ref new Platform::String(c_textBoxId));

            auto spacer = ref new xaml_shapes::Rectangle();
            spacer->Width = 10;
            spacer->Height = 800;

            auto panel = ref new xaml_controls::StackPanel();
            panel->Children->Append(textBox);
            panel->Children->Append(spacer);

            scrollViewer = ref new xaml_controls::ScrollViewer();
            scrollViewer->Width = 400;
            scrollViewer->Height = 200;
            scrollViewer->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            scrollViewer->VerticalAlignment = xaml::VerticalAlignment::Top;
            scrollViewer->Content = panel;
            TestServices::WindowHelper->WindowContent = scrollViewer;
        });
        TestServices::WindowHelper->WaitForIdle();

        const WindowlessChildReadings visible = ReadWindowlessChild();
        LogReadings(L"visible", visible);

        bool changeViewAccepted = false;
        RunOnUIThread([&]()
        {
            changeViewAccepted = scrollViewer->ChangeView(nullptr, 600.0, nullptr, true);
        });
        TestServices::WindowHelper->WaitForIdle();
        double verticalOffset = 0;
        RunOnUIThread([&]() { verticalOffset = scrollViewer->VerticalOffset; });
        LOG_OUTPUT(L"ChangeView accepted %d, vertical offset %f", changeViewAccepted, verticalOffset);

        const WindowlessChildReadings scrolledOut = ReadWindowlessChild();
        LogReadings(L"scrolled out", scrolledOut);

        VERIFY_IS_TRUE(visible.textBoxFound);
        VERIFY_IS_TRUE(visible.childFound);
        VERIFY_IS_TRUE(visible.childIsDistinct);
        VERIFY_IS_TRUE(visible.textBoxRect.right > visible.textBoxRect.left && visible.textBoxRect.bottom > visible.textBoxRect.top);
        // The child reports the TextBox's own bounds through the XAML site; RichEdit's text ranges lie inside them.
        VERIFY_IS_TRUE(AreEqual(visible.textBoxRect, visible.childRect));
        VERIFY_IS_TRUE(!visible.rangeRects.empty() && visible.rangeRects.size() % 4 == 0);
        VERIFY_IS_TRUE(RangeRectsInside(visible.rangeRects, visible.textBoxRect));
        VERIFY_IS_FALSE(visible.textBoxOffscreen);
        VERIFY_IS_FALSE(visible.childOffscreen);

        VERIFY_IS_TRUE(changeViewAccepted);
        VERIFY_ARE_EQUAL(600.0, verticalOffset);
        VERIFY_IS_TRUE(scrolledOut.textBoxFound);
        VERIFY_IS_TRUE(scrolledOut.childFound);
        VERIFY_IS_TRUE(scrolledOut.textBoxOffscreen);
        VERIFY_IS_TRUE(scrolledOut.childOffscreen);
        // Fully scrolled out, the TextBox reports an empty rectangle and the child follows it instead of keeping its visible bounds.
        VERIFY_IS_TRUE(::IsRectEmpty(&scrolledOut.textBoxRect));
        VERIFY_IS_TRUE(AreEqual(scrolledOut.textBoxRect, scrolledOut.childRect));
    }

} } } } } }
