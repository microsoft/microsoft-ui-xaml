// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextBoxViewCoverageIntegrationTests.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <TestEvent.h>
#include <TreeHelper.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <CustomSystemFontCollectionOverride.h>
#include <TextCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace TextCoverageTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    namespace
    {
        using xaml_automation::ScrollAmount;

        struct Offsets
        {
            double h = 0.0;
            double v = 0.0;
        };

        bool AreClose(double a, double b)
        {
            return std::fabs(a - b) < 0.05;
        }

        // lineCount lines, each lineLength characters long, separated by paragraph breaks.
        Platform::String^ MakeLines(int lineCount, int lineLength)
        {
            std::wstring text;
            for (int i = 0; i < lineCount; ++i)
            {
                if (i > 0)
                {
                    text += L'\r';
                }
                std::wstring line = L"Line " + std::to_wstring(i + 1) + L" ";
                while (static_cast<int>(line.size()) < lineLength)
                {
                    line += static_cast<wchar_t>(L'a' + (line.size() % 26));
                }
                text += line;
            }
            return ref new Platform::String(text.c_str());
        }

        // A top-left aligned, non-wrapping TextBox whose text overflows on both axes. UI thread only.
        xaml_controls::TextBox^ CreateScrollingTextBox(double width, double height, int lineCount, int lineLength)
        {
            auto textBox = ref new xaml_controls::TextBox();
            textBox->Width = width;
            textBox->Height = height;
            textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            textBox->AcceptsReturn = lineCount > 1;
            textBox->TextWrapping = xaml::TextWrapping::NoWrap;
            xaml_controls::ScrollViewer::SetHorizontalScrollBarVisibility(textBox, xaml_controls::ScrollBarVisibility::Auto);
            xaml_controls::ScrollViewer::SetVerticalScrollBarVisibility(textBox, xaml_controls::ScrollBarVisibility::Auto);
            textBox->Text = MakeLines(lineCount, lineLength);
            return textBox;
        }

        // The template ScrollViewer that hosts the text view. UI thread only.
        xaml_controls::ScrollViewer^ GetContentElement(xaml::FrameworkElement^ textControl)
        {
            return dynamic_cast<xaml_controls::ScrollViewer^>(TreeHelper::GetVisualChildByName(textControl, L"ContentElement"));
        }

        Offsets GetOffsets(xaml_controls::ScrollViewer^ scrollViewer)
        {
            Offsets offsets;
            RunOnUIThread([&]()
            {
                offsets.h = scrollViewer->HorizontalOffset;
                offsets.v = scrollViewer->VerticalOffset;
            });
            return offsets;
        }

        // Polls (bounded) until condition() holds on the UI thread.
        bool WaitUntil(const std::function<bool()>& condition, int attempts = 60)
        {
            for (int i = 0; i < attempts; ++i)
            {
                bool done = false;
                RunOnUIThread([&]() { done = condition(); });
                if (done)
                {
                    return true;
                }
                TestServices::WindowHelper->WaitForIdle();
                ::Sleep(50);
            }
            return false;
        }

        void SetContent(const std::function<xaml::UIElement^()>& createContent)
        {
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::Grid();
                root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
                root->Children->Append(createContent());
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
        }
    }

    bool TextBoxViewCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextBoxViewCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextBoxViewCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextBoxViewCoverageIntegrationTests::VerifyScrollProviderDrivesTextBoxViewLineAndPageScrolling()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_automation::Provider::IScrollProvider^ scrollProvider = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { scrollProvider = nullptr; scrollViewer = nullptr; textBox = nullptr; }); } catch (...) {}
        });

        // Non-square: the line step (16) and the page steps (viewport width/height) all differ.
        SetContent([&]() { textBox = CreateScrollingTextBox(150, 90, 30, 60); return textBox; });

        double viewportWidth = 0.0, viewportHeight = 0.0, scrollableWidth = 0.0, scrollableHeight = 0.0;
        RunOnUIThread([&]()
        {
            scrollViewer = GetContentElement(textBox);
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (!scrollViewer)
            {
                return;
            }
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scrollViewer);
            VERIFY_IS_NOT_NULL(peer);
            if (!peer)
            {
                return;
            }
            scrollProvider = dynamic_cast<xaml_automation::Provider::IScrollProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Scroll));
            VERIFY_IS_NOT_NULL(scrollProvider);
            viewportWidth = scrollViewer->ViewportWidth;
            viewportHeight = scrollViewer->ViewportHeight;
            scrollableWidth = scrollViewer->ScrollableWidth;
            scrollableHeight = scrollViewer->ScrollableHeight;
            LOG_OUTPUT(L"Viewport %.2f x %.2f, scrollable %.2f x %.2f.", viewportWidth, viewportHeight, scrollableWidth, scrollableHeight);
        });
        if (!scrollProvider)
        {
            return;
        }

        auto scroll = [&](ScrollAmount horizontal, ScrollAmount vertical)
        {
            RunOnUIThread([&]()
            {
                try
                {
                    scrollProvider->Scroll(horizontal, vertical);
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"IScrollProvider::Scroll failed with 0x%08x.", e->HResult);
                    VERIFY_FAIL(L"IScrollProvider::Scroll threw.");
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            auto offsets = GetOffsets(scrollViewer);
            LOG_OUTPUT(L"Scroll(%d, %d) -> offsets (%.2f, %.2f).", static_cast<int>(horizontal), static_cast<int>(vertical), offsets.h, offsets.v);
            return offsets;
        };

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(scrollProvider->VerticallyScrollable);
            VERIFY_IS_TRUE(scrollProvider->HorizontallyScrollable);
        });
        VERIFY_IS_GREATER_THAN(viewportWidth, viewportHeight + 16.0);
        VERIFY_IS_GREATER_THAN(scrollableHeight, viewportHeight + 16.0);
        VERIFY_IS_GREATER_THAN(scrollableWidth, viewportWidth + 16.0);

        struct Axis
        {
            bool horizontal;
            double viewport;
            double scrollable;
        };
        for (const Axis& axis : { Axis{ false, viewportHeight, scrollableHeight }, Axis{ true, viewportWidth, scrollableWidth } })
        {
            LOG_OUTPUT(L"%s axis.", axis.horizontal ? L"Horizontal" : L"Vertical");
            auto step = [&](ScrollAmount amount)
            {
                auto offsets = axis.horizontal ? scroll(amount, ScrollAmount::NoAmount) : scroll(ScrollAmount::NoAmount, amount);
                // The other axis never moves.
                VERIFY_IS_TRUE(AreClose(0.0, axis.horizontal ? offsets.v : offsets.h));
                return axis.horizontal ? offsets.h : offsets.v;
            };

            VERIFY_IS_TRUE(AreClose(0.0, step(ScrollAmount::SmallDecrement)));
            VERIFY_IS_TRUE(AreClose(16.0, step(ScrollAmount::SmallIncrement)));
            VERIFY_IS_TRUE(AreClose(16.0 + axis.viewport, step(ScrollAmount::LargeIncrement)));
            VERIFY_IS_TRUE(AreClose(axis.viewport, step(ScrollAmount::SmallDecrement)));
            VERIFY_IS_TRUE(AreClose(0.0, step(ScrollAmount::LargeDecrement)));

            // Page to the end: the last page is clamped to the extent and further steps keep the offset.
            double offset = 0.0;
            for (int i = 0; i < 40 && !AreClose(offset, axis.scrollable); ++i)
            {
                double next = step(ScrollAmount::LargeIncrement);
                VERIFY_IS_TRUE(AreClose(next, (std::min)(offset + axis.viewport, axis.scrollable)));
                offset = next;
            }
            VERIFY_IS_TRUE(AreClose(axis.scrollable, offset));
            VERIFY_IS_TRUE(AreClose(axis.scrollable, step(ScrollAmount::LargeIncrement)));
            VERIFY_IS_TRUE(AreClose(axis.scrollable, step(ScrollAmount::SmallIncrement)));
            VERIFY_IS_TRUE(AreClose(axis.scrollable - 16.0, step(ScrollAmount::SmallDecrement)));

            for (int i = 0; i < 40 && !AreClose(offset, 0.0); ++i)
            {
                offset = step(ScrollAmount::LargeDecrement);
            }
            VERIFY_IS_TRUE(AreClose(0.0, offset));
        }

        LOG_OUTPUT(L"Right-to-left: the text view mirrors the steps, so they still move the ScrollViewer's horizontal offset the same way.");
        RunOnUIThread([&]() { textBox->FlowDirection = xaml::FlowDirection::RightToLeft; });
        TestServices::WindowHelper->WaitForIdle();
        double offset = GetOffsets(scrollViewer).h;
        for (int i = 0; i < 40 && !AreClose(offset, 0.0); ++i)
        {
            offset = scroll(ScrollAmount::LargeDecrement, ScrollAmount::NoAmount).h;
        }
        VERIFY_IS_TRUE(AreClose(0.0, offset));
        VERIFY_IS_TRUE(AreClose(16.0, scroll(ScrollAmount::SmallIncrement, ScrollAmount::NoAmount).h));
        VERIFY_IS_TRUE(AreClose(16.0 + viewportWidth, scroll(ScrollAmount::LargeIncrement, ScrollAmount::NoAmount).h));
        VERIFY_IS_TRUE(AreClose(viewportWidth, scroll(ScrollAmount::SmallDecrement, ScrollAmount::NoAmount).h));
        VERIFY_IS_TRUE(AreClose(0.0, scroll(ScrollAmount::LargeDecrement, ScrollAmount::NoAmount).h));
    }

    void TextBoxViewCoverageIntegrationTests::VerifyMouseWheelAtBoundaryChainsAndCtrlWheelDefersToScrollOwner()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ScrollViewer^ outer = nullptr;
        xaml_controls::ScrollViewer^ inner = nullptr;
        bool ctrlDown = false;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                if (ctrlDown)
                {
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
                }
                RunOnUIThread([&]() { inner = nullptr; outer = nullptr; textBox = nullptr; });
            }
            catch (...) {}
        });

        EnsureForegroundWindow();
        SetContent([&]()
        {
            outer = ref new xaml_controls::ScrollViewer();
            outer->Width = 300;
            outer->Height = 200;
            outer->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            outer->VerticalAlignment = xaml::VerticalAlignment::Top;
            auto panel = ref new xaml_controls::StackPanel();
            auto spacerAbove = ref new xaml_controls::Border();
            spacerAbove->Height = 100;
            auto spacerBelow = ref new xaml_controls::Border();
            spacerBelow->Height = 600;
            textBox = CreateScrollingTextBox(220, 80, 40, 12);
            panel->Children->Append(spacerAbove);
            panel->Children->Append(textBox);
            panel->Children->Append(spacerBelow);
            outer->Content = panel;
            return outer;
        });

        double innerScrollable = 0.0;
        RunOnUIThread([&]()
        {
            inner = GetContentElement(textBox);
            VERIFY_IS_NOT_NULL(inner);
            if (inner)
            {
                innerScrollable = inner->ScrollableHeight;
            }
        });
        if (!inner)
        {
            return;
        }
        VERIFY_IS_GREATER_THAN(innerScrollable, 100.0);

        auto scrollTo = [&](xaml_controls::ScrollViewer^ target, double offset)
        {
            RunOnUIThread([&]() { target->ChangeView(nullptr, offset, nullptr, true); });
            VERIFY_IS_TRUE(WaitUntil([&]() { return AreClose(target->VerticalOffset, offset); }));
        };
        auto log = [&](const wchar_t* label)
        {
            auto o = GetOffsets(outer);
            auto i = GetOffsets(inner);
            LOG_OUTPUT(L"%s: outer %.2f, inner %.2f.", label, o.v, i.v);
            return std::make_pair(o.v, i.v);
        };

        LOG_OUTPUT(L"Wheel up over a TextBox already at its top scrolls the outer ScrollViewer up.");
        scrollTo(outer, 100.0);
        TestServices::InputHelper->ScrollMouseWheel(textBox, 1);
        VERIFY_IS_TRUE(WaitUntil([&]() { return outer->VerticalOffset < 99.0; }));
        TestServices::WindowHelper->WaitForIdle();
        auto offsets = log(L"After wheel up at top");
        VERIFY_IS_LESS_THAN(offsets.first, 99.0);
        VERIFY_IS_TRUE(AreClose(0.0, offsets.second));

        LOG_OUTPUT(L"Wheel down over a TextBox already at its bottom scrolls the outer ScrollViewer down.");
        scrollTo(outer, 0.0);
        scrollTo(inner, innerScrollable);
        TestServices::InputHelper->ScrollMouseWheel(textBox, -1);
        VERIFY_IS_TRUE(WaitUntil([&]() { return outer->VerticalOffset > 1.0; }));
        TestServices::WindowHelper->WaitForIdle();
        offsets = log(L"After wheel down at bottom");
        VERIFY_IS_GREATER_THAN(offsets.first, 1.0);
        VERIFY_IS_TRUE(AreClose(innerScrollable, offsets.second));

        LOG_OUTPUT(L"Away from the edges the wheel scrolls only the TextBox.");
        scrollTo(outer, 0.0);
        const double middle = std::floor(innerScrollable / 2);
        scrollTo(inner, middle);
        TestServices::InputHelper->ScrollMouseWheel(textBox, -1);
        VERIFY_IS_TRUE(WaitUntil([&]() { return inner->VerticalOffset > middle + 1.0; }));
        TestServices::WindowHelper->WaitForIdle();
        offsets = log(L"After wheel down in the middle");
        VERIFY_IS_TRUE(AreClose(0.0, offsets.first));
        const double innerBeforeCtrl = offsets.second;
        VERIFY_IS_LESS_THAN(innerBeforeCtrl, innerScrollable);

        LOG_OUTPUT(L"Ctrl+wheel in either direction leaves the TextBox and the outer ScrollViewer where they are.");
        for (int clicks : { -1, 1 })
        {
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
            ctrlDown = true;
            TestServices::InputHelper->ScrollMouseWheel(textBox, clicks);
            TestServices::WindowHelper->WaitForIdle();
            TestServices::WindowHelper->WaitForIdle();
            TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
            ctrlDown = false;
            TestServices::WindowHelper->WaitForIdle();
            offsets = log(L"After Ctrl+wheel");
            VERIFY_IS_TRUE(AreClose(innerBeforeCtrl, offsets.second));
            VERIFY_IS_TRUE(AreClose(0.0, offsets.first));
        }

        LOG_OUTPUT(L"Positive control: the same wheel without Ctrl scrolls the TextBox up again.");
        TestServices::InputHelper->ScrollMouseWheel(textBox, 1);
        VERIFY_IS_TRUE(WaitUntil([&]() { return inner->VerticalOffset < innerBeforeCtrl - 1.0; }));

        LOG_OUTPUT(L"With zooming enabled on the TextBox's ScrollViewer, Ctrl+wheel zooms it in and out.");
        RunOnUIThread([&]() { inner->ZoomMode = xaml_controls::ZoomMode::Enabled; });
        TestServices::WindowHelper->WaitForIdle();
        float zoomedIn = 1.0f;
        for (int clicks : { 1, -1 })
        {
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl");
            ctrlDown = true;
            TestServices::InputHelper->ScrollMouseWheel(textBox, clicks);
            const bool zoomed = WaitUntil([&]() { return clicks > 0 ? inner->ZoomFactor > 1.01f : inner->ZoomFactor < zoomedIn - 0.01f; });
            TestServices::WindowHelper->WaitForIdle();
            TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrl");
            ctrlDown = false;
            TestServices::WindowHelper->WaitForIdle();
            float zoom = 0.0f;
            RunOnUIThread([&]() { zoom = inner->ZoomFactor; });
            LOG_OUTPUT(L"Ctrl+wheel %d -> zoom factor %.3f.", clicks, zoom);
            VERIFY_IS_TRUE(zoomed);
            zoomedIn = clicks > 0 ? zoom : zoomedIn;
        }
        VERIFY_IS_GREATER_THAN(zoomedIn, 1.01f);
    }

    void TextBoxViewCoverageIntegrationTests::VerifyBringIntoViewOptionsOnTextBoxView()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml::UIElement^ view = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { view = nullptr; scrollViewer = nullptr; textBox = nullptr; }); } catch (...) {}
        });

        SetContent([&]() { textBox = CreateScrollingTextBox(150, 40, 1, 200); return textBox; });

        double viewportWidth = 0.0;
        RunOnUIThread([&]()
        {
            scrollViewer = GetContentElement(textBox);
            VERIFY_IS_NOT_NULL(scrollViewer);
            if (!scrollViewer)
            {
                return;
            }
            view = dynamic_cast<xaml::UIElement^>(scrollViewer->Content);
            VERIFY_IS_NOT_NULL(view);
            viewportWidth = scrollViewer->ViewportWidth;
            LOG_OUTPUT(L"Text view type: %s, viewport width %.2f, scrollable width %.2f.",
                view ? view->GetType()->FullName->Data() : L"(null)", viewportWidth, scrollViewer->ScrollableWidth);
        });
        if (!view)
        {
            return;
        }

        const wf::Rect target(600, 0, 10, 10);
        auto bringIntoView = [&](double horizontalOffset, double alignmentRatio)
        {
            RunOnUIThread([&]() { scrollViewer->ChangeView(0.0, nullptr, nullptr, true); });
            VERIFY_IS_TRUE(WaitUntil([&]() { return AreClose(scrollViewer->HorizontalOffset, 0.0); }));
            RunOnUIThread([&]()
            {
                auto options = ref new xaml::BringIntoViewOptions();
                options->AnimationDesired = false;
                options->TargetRect = target;
                options->HorizontalOffset = horizontalOffset;
                if (!std::isnan(alignmentRatio))
                {
                    options->HorizontalAlignmentRatio = alignmentRatio;
                }
                view->StartBringIntoView(options);
            });
            WaitUntil([&]() { return scrollViewer->HorizontalOffset > 0.0; });
            TestServices::WindowHelper->WaitForIdle();
            double offset = GetOffsets(scrollViewer).h;
            LOG_OUTPUT(L"BringIntoView(offset %.0f, ratio %.2f) -> horizontal offset %.2f.", horizontalOffset, alignmentRatio, offset);
            return offset;
        };
        auto verifyTargetVisible = [&](double offset)
        {
            VERIFY_IS_LESS_THAN_OR_EQUAL(offset, static_cast<double>(target.X) + 0.05);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(offset + viewportWidth, static_cast<double>(target.X + target.Width) - 0.05);
        };

        const double nan = std::numeric_limits<double>::quiet_NaN();
        LOG_OUTPUT(L"Without options the view scrolls just far enough to show the target at its right edge.");
        const double plain = bringIntoView(0.0, nan);
        VERIFY_IS_TRUE(AreClose(target.X + target.Width - viewportWidth, plain));
        verifyTargetVisible(plain);

        LOG_OUTPUT(L"A positive HorizontalOffset moves the target that much further into the viewport, a negative one the other way.");
        VERIFY_IS_TRUE(AreClose(plain - 20.0, bringIntoView(20.0, nan)));
        VERIFY_IS_TRUE(AreClose(plain + 20.0, bringIntoView(-20.0, nan)));

        // Product bug: CTextBoxView::MakeVisible applies the horizontal alignment adjustment to the target rect's Y
        // instead of its X, so a ratio of 0.5 leaves the target at the left edge instead of centering it. Once fixed,
        // also assert that the offset equals target.X + target.Width / 2 - viewportWidth / 2.
        LOG_OUTPUT(L"With a horizontal alignment ratio the target is still brought into view.");
        verifyTargetVisible(bringIntoView(0.0, 0.5));
    }

    void TextBoxViewCoverageIntegrationTests::VerifyHorizontalMouseWheelScrollsNoWrapTextBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { scrollViewer = nullptr; textBox = nullptr; }); } catch (...) {}
        });

        EnsureForegroundWindow();
        SetContent([&]() { textBox = CreateScrollingTextBox(150, 40, 1, 200); return textBox; });
        double scrollableWidth = 0.0;
        RunOnUIThread([&]()
        {
            scrollViewer = GetContentElement(textBox);
            scrollableWidth = scrollViewer ? scrollViewer->ScrollableWidth : 0.0;
        });
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        auto tilt = [](int delta)
        {
            INPUT input = {};
            input.type = INPUT_MOUSE;
            input.mi.dwFlags = MOUSEEVENTF_HWHEEL;
            input.mi.mouseData = static_cast<DWORD>(delta);
            UINT sent = ::SendInput(1, &input, sizeof(INPUT));
            LOG_OUTPUT(L"SendInput(HWHEEL %d) sent %u, last error %u.", delta, sent, ::GetLastError());
            VERIFY_ARE_EQUAL(1u, sent, L"The horizontal wheel input was injected.");
        };

        // InputHelper has no horizontal wheel, so tilt the wheel with SendInput over the TextBox.
        TestServices::InputHelper->MoveMouse(textBox);
        TestServices::WindowHelper->WaitForIdle();
        tilt(WHEEL_DELTA);
        VERIFY_IS_TRUE(WaitUntil([&]() { return scrollViewer->HorizontalOffset > 0.0; }, 30));
        TestServices::WindowHelper->WaitForIdle();
        auto right = GetOffsets(scrollViewer);
        LOG_OUTPUT(L"After right tilt: (%.2f, %.2f).", right.h, right.v);
        VERIFY_IS_LESS_THAN(right.h, scrollableWidth);
        VERIFY_IS_TRUE(AreClose(0.0, right.v));

        tilt(WHEEL_DELTA);
        VERIFY_IS_TRUE(WaitUntil([&]() { return AreClose(scrollViewer->HorizontalOffset, 2 * right.h); }, 30));

        tilt(-WHEEL_DELTA);
        VERIFY_IS_TRUE(WaitUntil([&]() { return AreClose(scrollViewer->HorizontalOffset, right.h); }, 30));
        tilt(-WHEEL_DELTA);
        VERIFY_IS_TRUE(WaitUntil([&]() { return AreClose(scrollViewer->HorizontalOffset, 0.0); }, 30));
    }

    void TextBoxViewCoverageIntegrationTests::VerifyRtlKeyboardLayoutCreatesRtlCaret()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml::XamlRoot^ xamlRoot = nullptr;
        HKL originalLayout = nullptr;
        HKL ltrLayout = nullptr;
        bool unloadLtrLayout = false;
        HKL loadedLayout = nullptr;
        bool unloadLoadedLayout = false;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    if (ltrLayout || loadedLayout)
                    {
                        ::ActivateKeyboardLayout(originalLayout, 0);
                    }
                    if (loadedLayout && unloadLoadedLayout)
                    {
                        ::UnloadKeyboardLayout(loadedLayout);
                    }
                    if (ltrLayout && unloadLtrLayout)
                    {
                        ::UnloadKeyboardLayout(ltrLayout);
                    }
                    scrollViewer = nullptr;
                    textBox = nullptr;
                    xamlRoot = nullptr;
                });
            }
            catch (...) {}
        });

        EnsureForegroundWindow();
        SetContent([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 200;
            textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            textBox->Text = L"abc";
            return textBox;
        });
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            scrollViewer = GetContentElement(textBox);
            xamlRoot = textBox->XamlRoot;
            originalLayout = ::GetKeyboardLayout(0);
        });
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        struct Caret { bool hasData = false; double width = 0; double height = 0; };
        auto readCaret = [&](const wchar_t* label)
        {
            Caret caret;
            RunOnUIThread([&]()
            {
                auto view = dynamic_cast<xaml::UIElement^>(scrollViewer->Content);
                int count = view ? xaml_media::VisualTreeHelper::GetChildrenCount(view) : 0;
                auto element = count > 0 ? dynamic_cast<xaml::FrameworkElement^>(xaml_media::VisualTreeHelper::GetChild(view, 0)) : nullptr;
                auto path = dynamic_cast<xaml_shapes::Path^>(element);
                caret.hasData = path && path->Data != nullptr;
                caret.width = element ? element->Width : 0;
                caret.height = element ? element->Height : 0;
                LOG_OUTPUT(L"%s: caret %s %.2f x %.2f, keyboard layout 0x%p.", label,
                    element ? element->GetType()->FullName->Data() : L"(none)", caret.width, caret.height, ::GetKeyboardLayout(0));
            });
            return caret;
        };
        // Forwards an input language change to the focused TextBox through the window-message path, then moves the caret.
        auto notifyLanguage = [&](HKL layout, const wchar_t* moveKey)
        {
            TestServices::WindowHelper->InjectWindowMessage(WM_INPUTLANGCHANGE, DEFAULT_CHARSET, static_cast<UINT>(reinterpret_cast<uintptr_t>(layout)), xamlRoot);
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(moveKey));
            TestServices::WindowHelper->WaitForIdle();
        };

        // Loads and activates a keyboard layout; reports whether it was not loaded before, so cleanup can unload it.
        auto loadLayout = [&](const wchar_t* klid, HKL& layout, bool& newlyLoaded)
        {
            RunOnUIThread([&]()
            {
                HKL before[64] = {};
                int countBefore = ::GetKeyboardLayoutList(ARRAYSIZE(before), before);
                layout = ::LoadKeyboardLayoutW(klid, KLF_ACTIVATE);
                newlyLoaded = layout && std::find(before, before + countBefore, layout) == before + countBefore;
                LOG_OUTPUT(L"LoadKeyboardLayout(%s) -> 0x%p (newly loaded %d).", klid, layout, newlyLoaded);
            });
        };

        // Establish a known LTR input language (en-US) for the baselines; the ambient layout may already be RTL.
        loadLayout(L"00000409", ltrLayout, unloadLtrLayout);
        VERIFY_IS_NOT_NULL(ltrLayout);
        if (!ltrLayout)
        {
            return;
        }
        notifyLanguage(ltrLayout, L"$d$_left#$u$_left");

        auto ltr = readCaret(L"English (US) layout");
        VERIFY_IS_GREATER_THAN(ltr.width, 0.0);
        VERIFY_IS_GREATER_THAN(ltr.height, 0.0);

        loadLayout(L"0000040D", loadedLayout, unloadLoadedLayout);
        VERIFY_IS_NOT_NULL(loadedLayout);
        if (!loadedLayout)
        {
            return;
        }
        notifyLanguage(loadedLayout, L"$d$_right#$u$_right");

        LOG_OUTPUT(L"An RTL input language gives the caret its direction indicator: a wider caret geometry of the same height.");
        auto rtl = readCaret(L"Hebrew layout");
        VERIFY_IS_TRUE(rtl.hasData);
        VERIFY_IS_GREATER_THAN(rtl.width, ltr.width);
        VERIFY_ARE_EQUAL(ltr.height, rtl.height);

        RunOnUIThread([&]() { ::ActivateKeyboardLayout(ltrLayout, 0); });
        notifyLanguage(ltrLayout, L"$d$_left#$u$_left");
        auto restored = readCaret(L"English (US) layout again");
        VERIFY_ARE_EQUAL(ltr.width, restored.width);
        VERIFY_ARE_EQUAL(ltr.height, restored.height);

        LOG_OUTPUT(L"At a fractional rasterization scale the RTL caret still carries its direction indicator.");
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(::Windows::Foundation::Size(400, 400), 1.25f);
        TestServices::WindowHelper->WaitForIdle();
        auto ltrScaled = readCaret(L"English (US) layout at scale 1.25");
        VERIFY_IS_GREATER_THAN(ltrScaled.width, 0.0);
        RunOnUIThread([&]() { ::ActivateKeyboardLayout(loadedLayout, 0); });
        notifyLanguage(loadedLayout, L"$d$_right#$u$_right");
        auto rtlScaled = readCaret(L"Hebrew layout at scale 1.25");
        VERIFY_IS_TRUE(rtlScaled.hasData);
        VERIFY_IS_GREATER_THAN(rtlScaled.width, ltrScaled.width);
        VERIFY_ARE_EQUAL(ltrScaled.height, rtlScaled.height);
        RunOnUIThread([&]() { ::ActivateKeyboardLayout(ltrLayout, 0); });
        notifyLanguage(ltrLayout, L"$d$_left#$u$_left");
    }
    void TextBoxViewCoverageIntegrationTests::VerifyRuntimeInheritedFormattingUpdatesRichEditDefaults()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::Grid^ themeHost = nullptr;
        xaml_controls::RichEditBox^ richEditBox = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { richEditBox = nullptr; themeHost = nullptr; }); } catch (...) {}
        });

        SetContent([&]()
        {
            themeHost = ref new xaml_controls::Grid();
            themeHost->RequestedTheme = xaml::ElementTheme::Light;
            richEditBox = ref new xaml_controls::RichEditBox();
            richEditBox->Width = 320;
            richEditBox->Height = 120;
            richEditBox->FontSize = 20;
            richEditBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            richEditBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            richEditBox->Document->SetText(mut::TextSetOptions::None, L"Hello world");
            themeHost->Children->Append(richEditBox);
            return themeHost;
        });

        struct Format
        {
            float size = 0;
            float spacing = 0;
            mut::FormatEffect italic = mut::FormatEffect::Undefined;
            std::wstring language;
            ::Windows::UI::Color foreground = {};
        };
        auto read = [&](const wchar_t* label)
        {
            TestServices::WindowHelper->WaitForIdle();
            Format format;
            RunOnUIThread([&]()
            {
                auto range = richEditBox->Document->GetRange(0, 5)->CharacterFormat;
                auto defaults = richEditBox->Document->GetDefaultCharacterFormat();
                format.size = range->Size;
                format.spacing = range->Spacing;
                format.italic = range->Italic;
                format.language = range->LanguageTag ? range->LanguageTag->Data() : L"";
                format.foreground = range->ForegroundColor;
                LOG_OUTPUT(L"%s: range size %.3f spacing %.3f italic %d language '%s' color %02x%02x%02x; default size %.3f italic %d.",
                    label, format.size, format.spacing, static_cast<int>(format.italic), format.language.c_str(),
                    format.foreground.R, format.foreground.G, format.foreground.B, defaults->Size, static_cast<int>(defaults->Italic));
            });
            return format;
        };

        // RichEdit sizes are in points (0.75 per pixel).
        auto initial = read(L"Initial");
        VERIFY_ARE_EQUAL(15.0f, initial.size);
        VERIFY_ARE_EQUAL(mut::FormatEffect::Off, initial.italic);

        {
            // Text scaling grows the 20px font (by a size-dependent factor), unless the control opts out.
            FontScaleOverride fontScale(1.5f);
            const float scaled = read(L"Font scale 1.5").size;
            VERIFY_IS_GREATER_THAN(scaled, 16.0f);
            VERIFY_IS_LESS_THAN_OR_EQUAL(scaled, 22.5f);
            RunOnUIThread([&]() { richEditBox->IsTextScaleFactorEnabled = false; });
            VERIFY_ARE_EQUAL(15.0f, read(L"Text scaling disabled").size);
            RunOnUIThread([&]() { richEditBox->IsTextScaleFactorEnabled = true; });
            VERIFY_ARE_EQUAL(scaled, read(L"Text scaling enabled again").size);
        }
        VERIFY_ARE_EQUAL(15.0f, read(L"Font scale restored").size);

        RunOnUIThread([&]() { richEditBox->FontStyle = ::Windows::UI::Text::FontStyle::Italic; });
        auto italic = read(L"FontStyle Italic");
        VERIFY_ARE_EQUAL(mut::FormatEffect::On, italic.italic);
        VERIFY_ARE_EQUAL(15.0f, italic.size);

        RunOnUIThread([&]() { richEditBox->CharacterSpacing = 250; });
        auto spaced = read(L"CharacterSpacing 250");
        VERIFY_IS_TRUE(std::fabs(spaced.spacing - 3.75f) < 0.05f);
        VERIFY_ARE_EQUAL(mut::FormatEffect::On, spaced.italic);

        // The initial language comes from the user's language settings, so pick a target that differs from it.
        const wchar_t* targetLanguage = (_wcsicmp(L"fr-FR", initial.language.c_str()) == 0) ? L"de-DE" : L"fr-FR";
        RunOnUIThread([&]() { richEditBox->Language = ref new Platform::String(targetLanguage); });
        auto changedLanguage = read(L"Language changed");
        VERIFY_ARE_EQUAL(0, _wcsicmp(targetLanguage, changedLanguage.language.c_str()));
        VERIFY_ARE_NOT_EQUAL(0, _wcsicmp(targetLanguage, initial.language.c_str()));

        LOG_OUTPUT(L"The default text color follows a theme switch of an ancestor.");
        VERIFY_IS_LESS_THAN_OR_EQUAL(initial.foreground.R, 60);
        RunOnUIThread([&]() { themeHost->RequestedTheme = xaml::ElementTheme::Dark; });
        auto dark = read(L"Dark theme");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(dark.foreground.R, 200);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(dark.foreground.G, 200);
        RunOnUIThread([&]() { themeHost->RequestedTheme = xaml::ElementTheme::Light; });
        auto light = read(L"Light theme again");
        VERIFY_IS_LESS_THAN_OR_EQUAL(light.foreground.R, 60);
        VERIFY_IS_LESS_THAN_OR_EQUAL(light.foreground.G, 60);

        LOG_OUTPUT(L"With TextReadingOrder UseFlowDirection the default paragraph direction follows FlowDirection.");
        auto paragraphRtl = [&](xaml::FlowDirection direction)
        {
            RunOnUIThread([&]()
            {
                richEditBox->TextReadingOrder = xaml::TextReadingOrder::UseFlowDirection;
                richEditBox->FlowDirection = direction;
            });
            TestServices::WindowHelper->WaitForIdle();
            auto rtl = mut::FormatEffect::Undefined;
            RunOnUIThread([&]()
            {
                rtl = richEditBox->Document->GetDefaultParagraphFormat()->RightToLeft;
                LOG_OUTPUT(L"FlowDirection %d: default paragraph RightToLeft %d, first paragraph %d.", static_cast<int>(direction),
                    static_cast<int>(rtl), static_cast<int>(richEditBox->Document->GetRange(0, 0)->ParagraphFormat->RightToLeft));
            });
            return rtl;
        };
        VERIFY_ARE_EQUAL(mut::FormatEffect::Off, paragraphRtl(xaml::FlowDirection::LeftToRight));
        VERIFY_ARE_EQUAL(mut::FormatEffect::On, paragraphRtl(xaml::FlowDirection::RightToLeft));
        VERIFY_ARE_EQUAL(mut::FormatEffect::Off, paragraphRtl(xaml::FlowDirection::LeftToRight));

        // With TextAlignment DetectFromContent no alignment default accompanies a FlowDirection change, so the
        // paragraph direction is the only default that tells the edit control about it.
        LOG_OUTPUT(L"The direction still follows FlowDirection when TextAlignment is DetectFromContent.");
        RunOnUIThread([&]() { richEditBox->TextAlignment = xaml::TextAlignment::DetectFromContent; });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(mut::FormatEffect::On, paragraphRtl(xaml::FlowDirection::RightToLeft));
        VERIFY_ARE_EQUAL(mut::FormatEffect::Off, paragraphRtl(xaml::FlowDirection::LeftToRight));
    }

    void TextBoxViewCoverageIntegrationTests::VerifyUseFlowDirectionReadingOrderAndJustifyAlignment()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { textBox = nullptr; }); } catch (...) {}
        });

        SetContent([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 300;
            textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            textBox->FlowDirection = xaml::FlowDirection::RightToLeft;
            textBox->Text = L"abc!";
            return textBox;
        });

        auto charX = [&](int index, bool trailing)
        {
            double x = 0;
            RunOnUIThread([&]() { x = textBox->GetRectFromCharacterIndex(index, trailing).X; });
            return x;
        };
        auto logOrder = [&](const wchar_t* label)
        {
            LOG_OUTPUT(L"%s: a %.2f, b %.2f, c %.2f, ! %.2f.", label, charX(0, false), charX(1, false), charX(2, false), charX(3, false));
        };

        logOrder(L"Detect from content");
        LOG_OUTPUT(L"UseFlowDirection in a right-to-left TextBox lays the trailing neutral '!' out on the paragraph's left end.");
        RunOnUIThread([&]() { textBox->TextReadingOrder = xaml::TextReadingOrder::UseFlowDirection; });
        TestServices::WindowHelper->WaitForIdle();
        logOrder(L"UseFlowDirection RTL");
        VERIFY_IS_LESS_THAN(charX(3, false), charX(0, false));
        VERIFY_IS_LESS_THAN(charX(0, false), charX(2, false));

        RunOnUIThread([&]() { textBox->FlowDirection = xaml::FlowDirection::LeftToRight; });
        TestServices::WindowHelper->WaitForIdle();
        logOrder(L"UseFlowDirection LTR");
        VERIFY_IS_GREATER_THAN(charX(3, false), charX(2, false));
        VERIFY_IS_GREATER_THAN(charX(2, false), charX(0, false));

        RunOnUIThread([&]() { textBox->FlowDirection = xaml::FlowDirection::RightToLeft; });
        TestServices::WindowHelper->WaitForIdle();
        logOrder(L"UseFlowDirection RTL again");
        VERIFY_IS_LESS_THAN(charX(3, false), charX(0, false));

        LOG_OUTPUT(L"Justify stretches a wrapped line to the right edge; Left does not.");
        RunOnUIThread([&]()
        {
            textBox->FlowDirection = xaml::FlowDirection::LeftToRight;
            textBox->TextWrapping = xaml::TextWrapping::Wrap;
            textBox->TextAlignment = xaml::TextAlignment::Left;
            // The long word wraps and leaves a wide gap at the end of the first line.
            textBox->Text = L"aa bb cc dd ee ff gg hh ii mmmmmmmmmmmmmmmmmmmmmmmm kk ll";
        });
        TestServices::WindowHelper->WaitForIdle();

        // Index of the last letter on the first line, and its trailing edge.
        auto firstLineEnd = [&](int* lastLetter)
        {
            double right = 0;
            RunOnUIThread([&]()
            {
                const float firstY = textBox->GetRectFromCharacterIndex(0, false).Y;
                int length = static_cast<int>(textBox->Text->Length());
                int index = 1;
                while (index < length && textBox->GetRectFromCharacterIndex(index, false).Y == firstY)
                {
                    ++index;
                }
                int last = index - 1;
                while (last > 0 && textBox->Text->Data()[last] == L' ')
                {
                    --last;
                }
                *lastLetter = last;
                right = textBox->GetRectFromCharacterIndex(last, true).X;
            });
            return right;
        };
        int leftLast = 0;
        const double leftRight = firstLineEnd(&leftLast);
        const double leftStart = charX(0, false);
        RunOnUIThread([&]() { textBox->TextAlignment = xaml::TextAlignment::Justify; });
        TestServices::WindowHelper->WaitForIdle();
        int justifyLast = 0;
        const double justifyRight = firstLineEnd(&justifyLast);
        LOG_OUTPUT(L"First line: last letter %d/%d, right edge Left %.2f vs Justify %.2f.", leftLast, justifyLast, leftRight, justifyRight);
        VERIFY_ARE_EQUAL(25, leftLast);
        VERIFY_ARE_EQUAL(leftLast, justifyLast);
        VERIFY_IS_GREATER_THAN(justifyRight, leftRight + 40.0);
        VERIFY_IS_TRUE(AreClose(leftStart, charX(0, false)));
    }

    void TextBoxViewCoverageIntegrationTests::VerifyShiftPageKeysExtendSelectionAcrossAnchor()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { textBox = nullptr; }); } catch (...) {}
        });

        EnsureForegroundWindow();
        SetContent([&]() { textBox = CreateScrollingTextBox(200, 90, 40, 10); return textBox; });
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);

        // Every line is 10 characters plus a paragraph break: the anchor is the start of line 20.
        const int anchor = 19 * 11;
        struct Selection { int start; int length; };
        auto press = [&](const wchar_t* keys)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(keys));
            TestServices::WindowHelper->WaitForIdle();
            Selection selection = {};
            RunOnUIThread([&]() { selection.start = textBox->SelectionStart; selection.length = textBox->SelectionLength; });
            LOG_OUTPUT(L"%s -> selection [%d, +%d].", keys, selection.start, selection.length);
            return selection;
        };
        auto placeCaret = [&]()
        {
            RunOnUIThread([&]() { textBox->Select(anchor, 0); });
            TestServices::WindowHelper->WaitForIdle();
        };
        const wchar_t* shiftPageDown = L"$d$_shift#$d$_pagedown#$u$_pagedown#$u$_shift";
        const wchar_t* shiftPageUp = L"$d$_shift#$d$_pageup#$u$_pageup#$u$_shift";

        // All lines have the same height, so a page up undoes a page down exactly and a page covers whole lines.
        LOG_OUTPUT(L"Extend down, shrink back to the anchor, then extend up across it.");
        placeCaret();
        auto down = press(shiftPageDown);
        VERIFY_ARE_EQUAL(anchor, down.start);
        VERIFY_IS_GREATER_THAN(down.length, 11);
        VERIFY_ARE_EQUAL(0, down.length % 11);
        auto back = press(shiftPageUp);
        VERIFY_ARE_EQUAL(anchor, back.start);
        VERIFY_ARE_EQUAL(0, back.length);
        auto above = press(shiftPageUp);
        VERIFY_ARE_EQUAL(anchor - down.length, above.start);
        VERIFY_ARE_EQUAL(down.length, above.length);

        LOG_OUTPUT(L"Extend up, shrink back to the anchor, then extend down across it.");
        placeCaret();
        auto up = press(shiftPageUp);
        VERIFY_ARE_EQUAL(anchor - down.length, up.start);
        VERIFY_ARE_EQUAL(down.length, up.length);
        auto backDown = press(shiftPageDown);
        VERIFY_ARE_EQUAL(anchor, backDown.start);
        VERIFY_ARE_EQUAL(0, backDown.length);
        auto below = press(shiftPageDown);
        VERIFY_ARE_EQUAL(anchor, below.start);
        VERIFY_ARE_EQUAL(down.length, below.length);

        LOG_OUTPUT(L"From a one-line selection below the anchor, one Shift+PageUp crosses the anchor; the start then stays active.");
        placeCaret();
        auto line = press(L"$d$_shift#$d$_down#$u$_down#$u$_shift");
        VERIFY_ARE_EQUAL(anchor, line.start);
        VERIFY_ARE_EQUAL(11, line.length);
        auto crossed = press(shiftPageUp);
        VERIFY_ARE_EQUAL(anchor + 11 - down.length, crossed.start);
        VERIFY_ARE_EQUAL(down.length - 11, crossed.length);
        auto again = press(shiftPageDown);
        VERIFY_ARE_EQUAL(anchor, again.start);
        VERIFY_ARE_EQUAL(11, again.length);
        LOG_OUTPUT(L"An unshifted PageDown collapses the selection.");
        VERIFY_ARE_EQUAL(0, press(L"$d$_pagedown#$u$_pagedown").length);
    }

    void TextBoxViewCoverageIntegrationTests::VerifyKeyboardContextMenuWithCaretScrolledOutOfView()
    {
        TestCleanupWrapper cleanup;

        struct MenuState
        {
            std::shared_ptr<Event> opened = std::make_shared<Event>();
            int count = 0;
            double left = 0;
            double top = 0;
        };
        auto state = std::make_shared<MenuState>();
        auto openingRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { openingRegistration.Detach(); scrollViewer = nullptr; textBox = nullptr; }); } catch (...) {}
        });

        EnsureForegroundWindow();
        SetContent([&]() { textBox = CreateScrollingTextBox(200, 90, 30, 10); return textBox; });
        RunOnUIThread([&]()
        {
            scrollViewer = GetContentElement(textBox);
            openingRegistration.Attach(textBox, ref new xaml_controls::ContextMenuOpeningEventHandler(
                [state](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args)
            {
                // Handled: the flyout stays closed.
                args->Handled = true;
                state->count++;
                state->left = args->CursorLeft;
                state->top = args->CursorTop;
                state->opened->Set();
            }));
        });
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrl#$d$_home#$u$_home#$u$_ctrl");
        TestServices::WindowHelper->WaitForIdle();

        // Opens the menu with Shift+F10; the caret and the scroll position stay as they are.
        auto openMenu = [&](const wchar_t* label, double expectedOffset)
        {
            state->opened->Reset();
            state->count = 0;
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift#$d$_f10#$u$_f10#$u$_shift");
            state->opened->WaitForNoThrow(std::chrono::milliseconds(5000));
            TestServices::WindowHelper->WaitForIdle();
            double offset = -1;
            int selectionStart = -1;
            RunOnUIThread([&]()
            {
                offset = scrollViewer->VerticalOffset;
                selectionStart = textBox->SelectionStart;
            });
            LOG_OUTPUT(L"%s: raised %d, cursor (%.2f, %.2f), vertical offset %.2f, selection start %d.",
                label, state->count, state->left, state->top, offset, selectionStart);
            VERIFY_ARE_EQUAL(1, state->count);
            VERIFY_ARE_EQUAL(0, selectionStart);
            VERIFY_IS_TRUE(AreClose(expectedOffset, offset));
        };

        LOG_OUTPUT(L"With the caret in view the menu opens at the caret, inside the TextBox.");
        openMenu(L"Caret in view", 0.0);
        double width = 0, height = 0;
        RunOnUIThread([&]() { width = textBox->ActualWidth; height = textBox->ActualHeight; });
        VERIFY_IS_GREATER_THAN_OR_EQUAL(state->left, 0.0);
        VERIFY_IS_LESS_THAN_OR_EQUAL(state->left, width);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(state->top, 0.0);
        VERIFY_IS_LESS_THAN(state->top, height / 2);

        // With the caret scrolled out of view the edit host anchors the menu at the viewport instead of the caret.
        // Product bug: RichEditOleCallback::GetContextMenu transforms CTextBoxView::GetViewportContentRect (which
        // includes the scroll offset) with the view's transform as if it were a view-local point, so the menu is
        // reported far above the TextBox (about twice the vertical offset). Once fixed, also assert here that
        // CursorLeft/CursorTop lie inside the TextBox.
        RunOnUIThread([&]() { scrollViewer->ChangeView(nullptr, 200.0, nullptr, true); });
        VERIFY_IS_TRUE(WaitUntil([&]() { return AreClose(scrollViewer->VerticalOffset, 200.0); }));
        openMenu(L"Caret scrolled out of view", 200.0);
    }
    void TextBoxViewCoverageIntegrationTests::VerifyCustomTemplateWithoutBorderElementAndContentPresenterPlaceholder()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBox^ textBox = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { textBox = nullptr; }); } catch (...) {}
        });

        EnsureForegroundWindow();
        SetContent([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            textBox->Width = 200;
            textBox->Height = 40;
            textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            textBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            textBox->PlaceholderText = L"Type here";
            textBox->Template = safe_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(
                L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='TextBox'>"
                L"  <Grid Background='White'>"
                L"    <ScrollViewer x:Name='ContentElement' Foreground='Black' HorizontalScrollMode='Disabled' VerticalScrollMode='Disabled' ZoomMode='Disabled'/>"
                L"    <ContentPresenter x:Name='PlaceholderTextContentPresenter' Content='{TemplateBinding PlaceholderText}' IsHitTestVisible='False'/>"
                L"  </Grid>"
                L"</ControlTemplate>"));
            return textBox;
        });

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(textBox, L"BorderElement"));
            auto placeholder = dynamic_cast<xaml_controls::ContentPresenter^>(TreeHelper::GetVisualChildByName(textBox, L"PlaceholderTextContentPresenter"));
            VERIFY_IS_NOT_NULL(placeholder);
            if (placeholder)
            {
                VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"Type here", safe_cast<Platform::String^>(placeholder->Content)));
            }
        });

        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        TestServices::KeyboardHelper->PressKeySequence(L"$d$_x#$u$_x#$d$_y#$u$_y#$d$_z#$u$_z");
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"xyz", textBox->Text));
            VERIFY_ARE_EQUAL(xaml::FocusState::Keyboard, textBox->FocusState);
            // Without a border the text starts at the content host's left edge.
            auto first = textBox->GetRectFromCharacterIndex(0, false);
            auto last = textBox->GetRectFromCharacterIndex(2, true);
            LOG_OUTPUT(L"Character 0 at x=%.2f, end of text at x=%.2f.", first.X, last.X);
            VERIFY_IS_GREATER_THAN_OR_EQUAL(first.X, 0.0f);
            VERIFY_IS_LESS_THAN(first.X, 8.0f);
            VERIFY_IS_GREATER_THAN(last.X, first.X);
        });
    }

}}}}}}