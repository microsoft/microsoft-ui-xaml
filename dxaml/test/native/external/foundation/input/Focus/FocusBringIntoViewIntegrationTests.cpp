// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "FocusBringIntoViewIntegrationTests.h"
#include <XamlTailored.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <FocusTestHelper.h>
#include <HostingCoverageTestHelpers.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

namespace
{
    // Inner ScrollViewer viewport of the TextBox scenes (non-square so the two axes cannot be swapped).
    const float c_viewportWidth = 200.0f;
    const float c_viewportHeight = 100.0f;
    const double c_textBoxHeight = 160.0;
    // Product constants of the bring-into-view handler: caret alignment threshold and padding.
    const float c_caretThreshold = 0.75f;
    const float c_padding = 20.0f;

    struct RequestRecord
    {
        IUnknown* target = nullptr;
        wf::Rect rect{};
    };

    // BringIntoViewRequested requests recorded while armed, keyed by the element that raised them.
    struct BringIntoViewLog
    {
        bool armed = false;
        // Marks every request after the first recorded one handled so it does not reach the ScrollViewer.
        bool handleFollowUps = false;
        std::vector<RequestRecord> requests;
    };

    template <typename TRegistration>
    void AttachRecorder(TRegistration& registration, xaml::UIElement^ element, std::shared_ptr<BringIntoViewLog> log)
    {
        IUnknown* const identity = IdentityOf(element);
        registration.Attach(element, ref new wf::TypedEventHandler<xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^>(
            [log, identity](xaml::UIElement^, xaml::BringIntoViewRequestedEventArgs^ args)
        {
            // Only requests raised by the element itself (not ones bubbling up from its template parts).
            if (log->armed && IdentityOf(args->TargetElement) == identity)
            {
                const wf::Rect rect = args->TargetRect;
                const bool handle = log->handleFollowUps && !log->requests.empty();
                LOG_OUTPUT(L"BringIntoViewRequested: TargetRect=(%.2f, %.2f, %.2f, %.2f)%s", rect.X, rect.Y, rect.Width, rect.Height,
                    handle ? L" (marked handled)" : L"");
                log->requests.push_back({ identity, rect });
                if (handle)
                {
                    args->Handled = true;
                }
            }
        }));
    }

    bool AreClose(float actual, float expected, float tolerance)
    {
        return std::fabs(actual - expected) <= tolerance;
    }

    bool RectMatches(const wf::Rect& actual, const wf::Rect& expected, float tolerance)
    {
        return AreClose(actual.X, expected.X, tolerance) && AreClose(actual.Y, expected.Y, tolerance) &&
            AreClose(actual.Width, expected.Width, tolerance) && AreClose(actual.Height, expected.Height, tolerance);
    }

    int CountMatches(const std::vector<RequestRecord>& requests, IUnknown* target, const wf::Rect& expected, float tolerance)
    {
        int count = 0;
        for (const auto& request : requests)
        {
            if (request.target == target && RectMatches(request.rect, expected, tolerance))
            {
                ++count;
            }
        }
        return count;
    }

    int CountRequests(const std::vector<RequestRecord>& requests, IUnknown* target)
    {
        int count = 0;
        for (const auto& request : requests)
        {
            count += (request.target == target) ? 1 : 0;
        }
        return count;
    }

    // StackPanel { Button; ScrollViewer (200x100, scrollable both ways) { TextBox (width x 160) } }.
    struct TextBoxScene
    {
        xaml_controls::Button^ before = nullptr;
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;
    };

    // Result of one keyboard focus on the TextBox of a TextBoxScene.
    struct FocusResult
    {
        wf::Point caret{};
        HRESULT caretHr = E_FAIL;
        double offsetsBeforeFocus[2] = { -1.0, -1.0 };
        double offsets[2] = { -1.0, -1.0 };
        double viewport[2] = { -1.0, -1.0 };
        std::vector<RequestRecord> requests;
        IUnknown* textBoxIdentity = nullptr;
    };

    TextBoxScene CreateTextBoxScene(double textBoxWidth, Platform::String^ text)
    {
        TextBoxScene scene;
        RunOnUIThread([&]()
        {
            scene.before = ref new xaml_controls::Button();
            scene.before->Content = L"Before";

            scene.textBox = ref new xaml_controls::TextBox();
            scene.textBox->Width = textBoxWidth;
            scene.textBox->Height = c_textBoxHeight;
            scene.textBox->FontSize = 20;
            scene.textBox->AcceptsReturn = true;
            scene.textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            scene.textBox->VerticalAlignment = xaml::VerticalAlignment::Top;
            scene.textBox->Text = text;

            scene.scrollViewer = ref new xaml_controls::ScrollViewer();
            scene.scrollViewer->Width = c_viewportWidth;
            scene.scrollViewer->Height = c_viewportHeight;
            scene.scrollViewer->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            scene.scrollViewer->HorizontalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
            scene.scrollViewer->VerticalScrollBarVisibility = xaml_controls::ScrollBarVisibility::Auto;
            scene.scrollViewer->Content = scene.textBox;

            auto root = ref new xaml_controls::StackPanel();
            root->Children->Append(scene.before);
            root->Children->Append(scene.scrollViewer);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        return scene;
    }

    // Places the caret (at caretIndex, or at the end when negative) while the TextBox has (programmatic) focus, so its
    // caret element exists and is positioned, moves focus away, scrolls back to the origin and then gives the TextBox
    // keyboard focus.
    FocusResult KeyboardFocusWithCaretAt(const TextBoxScene& scene, std::shared_ptr<BringIntoViewLog> log, int caretIndex)
    {
        FocusResult result;
        int length = 0;

        FocusTestHelper::EnsureFocus(scene.textBox, xaml::FocusState::Programmatic);
        RunOnUIThread([&]()
        {
            length = static_cast<int>(scene.textBox->Text->Length());
            scene.textBox->Select(caretIndex < 0 ? length : caretIndex, 0);
        });
        TestServices::WindowHelper->WaitForIdle();

        FocusTestHelper::EnsureFocus(scene.before, xaml::FocusState::Programmatic);
        RunOnUIThread([&]()
        {
            scene.scrollViewer->ChangeView(0.0, 0.0, nullptr, true /*disableAnimation*/);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            result.offsetsBeforeFocus[0] = scene.scrollViewer->HorizontalOffset;
            result.offsetsBeforeFocus[1] = scene.scrollViewer->VerticalOffset;
            // Caret position: leading edge of the caret character, or trailing edge of the last character when the
            // caret is at the end. GetRectFromCharacterIndex is relative to the text view, while the bring-into-view
            // handler uses the caret relative to the TextBox; the template insets the text view by BorderThickness
            // plus Padding (the header row is empty).
            try
            {
                const wf::Rect caret = (caretIndex >= 0) ?
                    scene.textBox->GetRectFromCharacterIndex(caretIndex, false) :
                    scene.textBox->GetRectFromCharacterIndex(length - 1, true);
                const xaml::Thickness border = scene.textBox->BorderThickness;
                const xaml::Thickness padding = scene.textBox->Padding;
                LOG_OUTPUT(L"Caret in the text view=(%.2f, %.2f), inset=(%.2f, %.2f).", caret.X, caret.Y,
                    border.Left + padding.Left, border.Top + padding.Top);
                result.caret = wf::Point(
                    caret.X + static_cast<float>(border.Left + padding.Left),
                    caret.Y + static_cast<float>(border.Top + padding.Top));
                result.caretHr = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                result.caretHr = e->HResult;
            }
            result.textBoxIdentity = IdentityOf(scene.textBox);
            log->requests.clear();
            // The TextBox follows the focus request with its own caret requests; they would race with the focus
            // request's scroll animation, so they are kept from the ScrollViewer and the final offsets reflect the
            // focus request alone.
            log->handleFollowUps = true;
            log->armed = true;
        });

        FocusTestHelper::EnsureFocus(scene.textBox, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            log->armed = false;
            result.requests = log->requests;
            result.offsets[0] = scene.scrollViewer->HorizontalOffset;
            result.offsets[1] = scene.scrollViewer->VerticalOffset;
            result.viewport[0] = scene.scrollViewer->ViewportWidth;
            result.viewport[1] = scene.scrollViewer->ViewportHeight;
        });

        LOG_OUTPUT(L"Caret=(%.2f, %.2f), offsets=(%.2f, %.2f), %u requests from the TextBox.",
            result.caret.X, result.caret.Y, result.offsets[0], result.offsets[1], static_cast<unsigned int>(result.requests.size()));
        VERIFY_ARE_EQUAL(S_OK, result.caretHr);
        VERIFY_ARE_EQUAL(0.0, result.offsetsBeforeFocus[0]);
        VERIFY_ARE_EQUAL(0.0, result.offsetsBeforeFocus[1]);
        VERIFY_ARE_EQUAL(static_cast<double>(c_viewportWidth), result.viewport[0]);
        VERIFY_ARE_EQUAL(static_cast<double>(c_viewportHeight), result.viewport[1]);
        return result;
    }

    void VerifyFocusRequest(const FocusResult& result, const wf::Rect& expected, float tolerance)
    {
        LOG_OUTPUT(L"Expecting exactly one request for (%.2f, %.2f, %.2f, %.2f).", expected.X, expected.Y, expected.Width, expected.Height);
        VERIFY_ARE_EQUAL(1, CountMatches(result.requests, result.textBoxIdentity, expected, tolerance));
        // It is the first request, the only one that reaches the ScrollViewer.
        VERIFY_IS_FALSE(result.requests.empty());
        VERIFY_IS_TRUE(RectMatches(result.requests.front().rect, expected, tolerance));
    }
}

bool FocusBringIntoViewIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool FocusBringIntoViewIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool FocusBringIntoViewIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void FocusBringIntoViewIntegrationTests::KeyboardFocusOnOversizeTextBoxAlignsCaretBackEdge()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 400), 1.0f);

    const double textBoxWidth = 300.0; // Below 1.75 viewport widths.
    auto log = std::make_shared<BringIntoViewLog>();
    auto registration = CreateSafeEventRegistration(xaml::UIElement, BringIntoViewRequested);

    // Five lines; the caret at the end sits after twelve characters of the last line.
    auto scene = CreateTextBoxScene(textBoxWidth, L"a\rb\rc\rd\rMMMMMMMMMMMM");
    auto release = wil::scope_exit([&]()
    {
        RunCleanupStepOnUIThread([&]() { if (registration.IsAttached()) { registration.Detach(); } });
        RunCleanupStepOnUIThread([&]() { scene = {}; });
    });
    RunOnUIThread([&]()
    {
        AttachRecorder(registration, scene.textBox, log);
    });

    LOG_OUTPUT(L"Control: caret at the start, front edges stay aligned.");
    const FocusResult atStart = KeyboardFocusWithCaretAt(scene, log, 0);
    VERIFY_IS_TRUE(atStart.caret.X < c_viewportWidth * c_caretThreshold);
    VERIFY_IS_TRUE(atStart.caret.Y < c_viewportHeight * c_caretThreshold);
    VerifyFocusRequest(atStart, wf::Rect(0.0f, 0.0f, c_viewportWidth, c_viewportHeight), 0.01f);
    VERIFY_ARE_EQUAL(0.0, atStart.offsets[0]);
    VERIFY_ARE_EQUAL(0.0, atStart.offsets[1]);

    LOG_OUTPUT(L"Caret at the end, past three quarters of the viewport on both axes: back edges are aligned.");
    const FocusResult atEnd = KeyboardFocusWithCaretAt(scene, log, -1 /*end*/);
    VERIFY_IS_TRUE(atEnd.caret.X >= c_viewportWidth * c_caretThreshold);
    VERIFY_IS_TRUE(atEnd.caret.Y >= c_viewportHeight * c_caretThreshold);
    VERIFY_IS_TRUE(atEnd.caret.X < textBoxWidth);
    const float backX = static_cast<float>(textBoxWidth) - c_viewportWidth;
    const float backY = static_cast<float>(c_textBoxHeight) - c_viewportHeight;
    VerifyFocusRequest(atEnd, wf::Rect(backX, backY, c_viewportWidth, c_viewportHeight), 0.01f);
    VERIFY_ARE_EQUAL(static_cast<double>(backX), atEnd.offsets[0]);
    VERIFY_ARE_EQUAL(static_cast<double>(backY), atEnd.offsets[1]);
    VERIFY_ARE_EQUAL(0, CountMatches(atEnd.requests, atEnd.textBoxIdentity, wf::Rect(0.0f, 0.0f, c_viewportWidth, c_viewportHeight), 0.01f));
}

void FocusBringIntoViewIntegrationTests::KeyboardFocusCaretAlignmentThreshold()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 400), 1.0f);

    // One line: the caret stays above three quarters of the viewport height, so only the X alignment changes.
    Platform::String^ text = L"MMMMMMMMMMMMMMM";
    const double narrowWidth = 345.0;
    const double wideWidth = 355.0;

    for (const double textBoxWidth : { narrowWidth, wideWidth })
    {
        LOG_OUTPUT(L"TextBox width %.0f (threshold is %.0f).", textBoxWidth, c_viewportWidth * (1.0f + c_caretThreshold));
        auto log = std::make_shared<BringIntoViewLog>();
        auto registration = CreateSafeEventRegistration(xaml::UIElement, BringIntoViewRequested);
        auto scene = CreateTextBoxScene(textBoxWidth, text);
        auto release = wil::scope_exit([&]()
        {
            RunCleanupStepOnUIThread([&]() { if (registration.IsAttached()) { registration.Detach(); } });
            RunCleanupStepOnUIThread([&]() { scene = {}; });
        });
        RunOnUIThread([&]()
        {
            AttachRecorder(registration, scene.textBox, log);
        });

        const FocusResult result = KeyboardFocusWithCaretAt(scene, log, -1 /*end*/);
        const float caretX = result.caret.X;
        const float width = static_cast<float>(textBoxWidth);
        VERIFY_IS_TRUE(caretX >= c_viewportWidth * c_caretThreshold);
        VERIFY_IS_TRUE(caretX < width);
        // Far enough right that the caret-aligned rectangle of the wide TextBox gets both side paddings.
        VERIFY_IS_TRUE(caretX > static_cast<float>(wideWidth) - (c_viewportWidth - 2 * c_padding));
        VERIFY_IS_TRUE(result.caret.Y < c_viewportHeight * c_caretThreshold);

        const wf::Rect backEdge(width - c_viewportWidth, 0.0f, c_viewportWidth, c_viewportHeight);
        if (textBoxWidth < c_viewportWidth * (1.0f + c_caretThreshold))
        {
            VerifyFocusRequest(result, backEdge, 0.01f);
        }
        else
        {
            // From the caret to the TextBox's right edge, padded on both sides.
            VerifyFocusRequest(result, wf::Rect(caretX - c_padding, 0.0f, width - caretX + 2 * c_padding, c_viewportHeight), 1.0f);
            VERIFY_ARE_EQUAL(0, CountMatches(result.requests, result.textBoxIdentity, backEdge, 0.5f));
        }
        // Both rectangles end at (or past) the right edge, so the ScrollViewer scrolls to its end.
        VERIFY_ARE_EQUAL(textBoxWidth - c_viewportWidth, result.offsets[0]);
        VERIFY_ARE_EQUAL(0.0, result.offsets[1]);

        RunOnUIThread([&]()
        {
            registration.Detach();
            TestServices::WindowHelper->WindowContent = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
    }
}

void FocusBringIntoViewIntegrationTests::KeyboardFocusInScrollPortCanvasRootRaisesBringIntoView()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 400), 1.0f);

    const float windowHeight = 400.0f;
    const float shortHeight = windowHeight - 30.0f; // Room for the top padding only.
    const float tallHeight = windowHeight + 50.0f;  // Taller than the window.
    const float buttonWidth = 120.0f;

    auto log = std::make_shared<BringIntoViewLog>();
    auto registrationShort = CreateSafeEventRegistration(xaml::UIElement, BringIntoViewRequested);
    auto registrationTall = CreateSafeEventRegistration(xaml::UIElement, BringIntoViewRequested);
    auto registrationPopup = CreateSafeEventRegistration(xaml::UIElement, BringIntoViewRequested);

    xaml_controls::Canvas^ canvas = nullptr;
    xaml_controls::Button^ shortButton = nullptr;
    xaml_controls::Button^ tallButton = nullptr;
    xaml_controls::Button^ popupButton = nullptr;
    xaml_controls::Primitives::Popup^ popup = nullptr;
    IUnknown* shortId = nullptr;
    IUnknown* tallId = nullptr;
    IUnknown* popupId = nullptr;

    auto release = wil::scope_exit([&]()
    {
        RunCleanupStepOnUIThread([&]()
        {
            for (auto* registration : { &registrationShort, &registrationTall, &registrationPopup })
            {
                if (registration->IsAttached())
                {
                    registration->Detach();
                }
            }
        });
        RunCleanupStepOnUIThread([&]()
        {
            if (popup)
            {
                popup->IsOpen = false;
                popup->Child = nullptr;
            }
            popup = nullptr;
            popupButton = nullptr;
            shortButton = nullptr;
            tallButton = nullptr;
            canvas = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        // A Canvas window content gets no root ScrollViewer; its height makes it vertically scrollable.
        canvas = ref new xaml_controls::Canvas();
        canvas->Width = 500;
        canvas->Height = 3000;

        const auto addButton = [&](double height, double left)
        {
            auto button = ref new xaml_controls::Button();
            button->Width = buttonWidth;
            button->Height = height;
            xaml_controls::Canvas::SetLeft(button, left);
            xaml_controls::Canvas::SetTop(button, 100);
            canvas->Children->Append(button);
            return button;
        };
        shortButton = addButton(shortHeight, 20);
        tallButton = addButton(tallHeight, 200);
        TestServices::WindowHelper->WindowContent = canvas;
    });
    TestServices::WindowHelper->WaitForIdle();

    float rootHeight = 0.0f;
    bool hasRootScrollViewer = true;
    RunOnUIThread([&]()
    {
        rootHeight = canvas->XamlRoot->Size.Height;
        hasRootScrollViewer = dynamic_cast<xaml_controls::ScrollContentPresenter^>(xaml_media::VisualTreeHelper::GetParent(canvas)) != nullptr;

        popupButton = ref new xaml_controls::Button();
        popupButton->Width = buttonWidth;
        popupButton->Height = 40;
        popup = ref new xaml_controls::Primitives::Popup();
        popup->XamlRoot = canvas->XamlRoot;
        popup->Child = popupButton;
        popup->HorizontalOffset = 350;
        popup->VerticalOffset = 150;
        popup->IsOpen = true;

        shortId = IdentityOf(shortButton);
        tallId = IdentityOf(tallButton);
        popupId = IdentityOf(popupButton);
        AttachRecorder(registrationShort, shortButton, log);
        AttachRecorder(registrationTall, tallButton, log);
        AttachRecorder(registrationPopup, popupButton, log);
    });
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(windowHeight, rootHeight);
    VERIFY_IS_FALSE(hasRootScrollViewer, L"A Canvas content must not be wrapped in a root ScrollViewer.");

    const auto focusAndCollect = [&](xaml_controls::Control^ target, xaml::FocusState state)
    {
        RunOnUIThread([&]()
        {
            log->requests.clear();
            log->armed = true;
        });
        FocusTestHelper::EnsureFocus(target, state);
        TestServices::WindowHelper->WaitForIdle();
        std::vector<RequestRecord> requests;
        RunOnUIThread([&]()
        {
            log->armed = false;
            requests = log->requests;
        });
        return requests;
    };

    LOG_OUTPUT(L"Before the Canvas is a scroll port, keyboard focus has no scroller to bring the element into.");
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(focusAndCollect(shortButton, xaml::FocusState::Keyboard).size()));
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(focusAndCollect(popupButton, xaml::FocusState::Keyboard).size()));

    RunOnUIThread([&]()
    {
        xaml::UIElement::RegisterAsScrollPort(canvas);
    });

    LOG_OUTPUT(L"Canvas child: padded by 20 at the top; the bottom padding would exceed the window height.");
    auto requests = focusAndCollect(shortButton, xaml::FocusState::Keyboard);
    VERIFY_ARE_EQUAL(1, CountRequests(requests, shortId));
    VERIFY_ARE_EQUAL(1, CountMatches(requests, shortId, wf::Rect(0.0f, -c_padding, buttonWidth, shortHeight + c_padding), 0.01f));

    LOG_OUTPUT(L"Taller-than-window child: clipped to the window height, no padding.");
    requests = focusAndCollect(tallButton, xaml::FocusState::Keyboard);
    VERIFY_ARE_EQUAL(1, CountRequests(requests, tallId));
    VERIFY_ARE_EQUAL(1, CountMatches(requests, tallId, wf::Rect(0.0f, 0.0f, buttonWidth, windowHeight), 0.01f));

    LOG_OUTPUT(L"Popup child (no scroller ancestor): the root Canvas is used, padded by 20 at the top and bottom.");
    requests = focusAndCollect(popupButton, xaml::FocusState::Keyboard);
    VERIFY_ARE_EQUAL(1, CountRequests(requests, popupId));
    VERIFY_ARE_EQUAL(1, CountMatches(requests, popupId, wf::Rect(0.0f, -c_padding, buttonWidth, 40.0f + 2 * c_padding), 0.01f));

    LOG_OUTPUT(L"Programmatic focus does not bring the element into view.");
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(focusAndCollect(shortButton, xaml::FocusState::Programmatic).size()));
}

void FocusBringIntoViewIntegrationTests::KeyboardFocusInBottomAppBarScrollViewerRaisesBringIntoView()
{
    TestCleanupWrapper cleanup;
    TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 400), 1.0f);

    auto log = std::make_shared<BringIntoViewLog>();
    auto registration = CreateSafeEventRegistration(xaml::UIElement, BringIntoViewRequested);
    auto otherRegistration = CreateSafeEventRegistration(xaml::UIElement, BringIntoViewRequested);

    xaml_controls::Canvas^ canvas = nullptr;
    xaml_controls::Page^ page = nullptr;
    xaml_controls::AppBar^ appBar = nullptr;
    xaml_controls::Button^ barButton = nullptr;
    xaml_controls::Button^ otherBarButton = nullptr;
    IUnknown* barButtonId = nullptr;

    auto release = wil::scope_exit([&]()
    {
        RunCleanupStepOnUIThread([&]()
        {
            for (auto* attached : { &registration, &otherRegistration })
            {
                if (attached->IsAttached())
                {
                    attached->Detach();
                }
            }
        });
        RunCleanupStepOnUIThread([&]()
        {
            if (appBar)
            {
                appBar->IsOpen = false;
            }
            if (page)
            {
                page->BottomAppBar = nullptr;
            }
        });
        try
        {
            TestServices::WindowHelper->WaitForIdle();
        }
        catch (...)
        {
            LOG_OUTPUT(L"Waiting for idle after closing the app bar failed.");
        }
        RunCleanupStepOnUIThread([&]()
        {
            barButton = nullptr;
            otherBarButton = nullptr;
            appBar = nullptr;
            page = nullptr;
            canvas = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        // A Canvas window content gets no root ScrollViewer and is not a scroller, so the focused element is classified by
        // the popup that hosts it; the buttons' own scroller is the ScrollViewer inside the app bar.
        canvas = ref new xaml_controls::Canvas();
        canvas->Width = 500;
        canvas->Height = 400;

        page = ref new xaml_controls::Page();
        page->Width = 500;
        page->Height = 400;
        canvas->Children->Append(page);

        const auto createButton = [](Platform::String^ content)
        {
            auto button = ref new xaml_controls::Button();
            button->Content = content;
            button->Width = 120;
            button->Height = 40;
            return button;
        };
        barButton = createButton(L"In bar");
        otherBarButton = createButton(L"Other");
        auto buttons = ref new xaml_controls::StackPanel();
        buttons->Orientation = xaml_controls::Orientation::Horizontal;
        buttons->Children->Append(otherBarButton);
        buttons->Children->Append(barButton);
        auto scrollViewer = ref new xaml_controls::ScrollViewer();
        scrollViewer->Height = 60;
        scrollViewer->Content = buttons;

        appBar = ref new xaml_controls::AppBar();
        appBar->Content = scrollViewer;
        appBar->IsOpen = true;
        page->BottomAppBar = appBar;

        TestServices::WindowHelper->WindowContent = canvas;
    });
    TestServices::WindowHelper->WaitForIdle();

    bool hasRootScrollViewer = true;
    bool barIsOpen = false;
    bool buttonInOpenPopup = false;
    RunOnUIThread([&]()
    {
        hasRootScrollViewer = dynamic_cast<xaml_controls::ScrollContentPresenter^>(xaml_media::VisualTreeHelper::GetParent(canvas)) != nullptr;
        barIsOpen = appBar->IsOpen;

        // The bottom app bar is hosted in an open popup of this XamlRoot, which contains the button.
        std::vector<IUnknown*> ancestors;
        for (xaml::DependencyObject^ current = barButton; current != nullptr; current = xaml_media::VisualTreeHelper::GetParent(current))
        {
            ancestors.push_back(IdentityOf(current));
        }
        auto openPopups = xaml_media::VisualTreeHelper::GetOpenPopupsForXamlRoot(canvas->XamlRoot);
        for (unsigned int i = 0; i < openPopups->Size; ++i)
        {
            IUnknown* child = IdentityOf(openPopups->GetAt(i)->Child);
            buttonInOpenPopup = buttonInOpenPopup || (child != nullptr && std::find(ancestors.begin(), ancestors.end(), child) != ancestors.end());
        }

        barButtonId = IdentityOf(barButton);
        AttachRecorder(registration, barButton, log);
        AttachRecorder(otherRegistration, otherBarButton, log);
    });
    VERIFY_IS_FALSE(hasRootScrollViewer, L"A Canvas content must not be wrapped in a root ScrollViewer.");
    VERIFY_IS_TRUE(barIsOpen);
    VERIFY_IS_TRUE(buttonInOpenPopup);

    const auto focusAndCollect = [&](xaml_controls::Control^ target, xaml::FocusState state)
    {
        RunOnUIThread([&]()
        {
            log->requests.clear();
            log->armed = true;
        });
        FocusTestHelper::EnsureFocus(target, state);
        TestServices::WindowHelper->WaitForIdle();
        std::vector<RequestRecord> requests;
        RunOnUIThread([&]()
        {
            log->armed = false;
            requests = log->requests;
        });
        return requests;
    };

    // Opening the app bar may already have focused one of its buttons; start from the other one.
    FocusTestHelper::EnsureFocus(otherBarButton, xaml::FocusState::Programmatic);

    LOG_OUTPUT(L"Programmatic focus on an app bar button does not bring it into view.");
    const auto programmaticRequests = focusAndCollect(barButton, xaml::FocusState::Programmatic);
    bool programmaticFocusMoved = false;
    RunOnUIThread([&]() { programmaticFocusMoved = IdentityOf(xaml_input::FocusManager::GetFocusedElement(canvas->XamlRoot)) == barButtonId; });

    FocusTestHelper::EnsureFocus(otherBarButton, xaml::FocusState::Programmatic);

    LOG_OUTPUT(L"Keyboard focus on an app bar button brings it into view within the app bar's ScrollViewer.");
    const auto keyboardRequests = focusAndCollect(barButton, xaml::FocusState::Keyboard);
    LOG_OUTPUT(L"Requests on the app bar button after keyboard focus: %d", CountRequests(keyboardRequests, barButtonId));

    bool barStillOpen = false;
    RunOnUIThread([&]() { barStillOpen = appBar->IsOpen; });

    VERIFY_IS_TRUE(programmaticFocusMoved);
    VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(programmaticRequests.size()));
    VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(keyboardRequests.size()));
    VERIFY_ARE_EQUAL(1, CountRequests(keyboardRequests, barButtonId));
    VERIFY_IS_TRUE(barStillOpen);
}

}
