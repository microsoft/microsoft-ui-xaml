// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichEditBoxHostIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <AutomationClient\AutomationGenericTests.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation;
using namespace test_infra;

namespace RichEditBoxHostMocks {

    // Counts the automation peers the framework requests from this RichEditBox.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class PeerCountingRichEditBox sealed : public xaml_controls::RichEditBox
    {
    public:
        property int CreatedPeers { int get() { return m_createdPeers; } }

    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            ++m_createdPeers;
            return ref new xaml_automation_peers::RichEditBoxAutomationPeer(this);
        }

    private:
        int m_createdPeers = 0;
    };
}

namespace
{
    using Microsoft::UI::Input::InputSystemCursorShape;
    using RichEditBoxHostMocks::PeerCountingRichEditBox;

    // Records the AutomationId of every UIA TextChanged sender (cached with the event, so no provider call-back).
    struct TextChangedRecords
    {
        std::mutex lock;
        std::vector<std::wstring> senders;
    };

    class TextChangedRecorder : public wrl::RuntimeClass<wrl::RuntimeClassFlags<wrl::ClassicCom>, IUIAutomationEventHandler, wrl::FtmBase>
    {
    public:
        explicit TextChangedRecorder(std::shared_ptr<TextChangedRecords> records) : m_records(std::move(records)) {}

        IFACEMETHODIMP HandleAutomationEvent(_In_ IUIAutomationElement* sender, EVENTID eventId) override
        {
            std::wstring id = (eventId == UIA_Text_TextChangedEventId) ? L"<no id>" : L"<other event>";
            wil::unique_bstr automationId;
            if (eventId == UIA_Text_TextChangedEventId && sender && SUCCEEDED(sender->get_CachedAutomationId(&automationId)) && automationId)
            {
                id = automationId.get();
            }
            std::lock_guard<std::mutex> guard(m_records->lock);
            m_records->senders.push_back(id);
            return S_OK;
        }

    private:
        std::shared_ptr<TextChangedRecords> m_records;
    };

    std::vector<std::wstring> CopySenders(const std::shared_ptr<TextChangedRecords>& records)
    {
        std::lock_guard<std::mutex> guard(records->lock);
        return records->senders;
    }

    bool WaitUntil(const std::function<bool()>& condition, std::chrono::milliseconds timeout = std::chrono::seconds(10))
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!condition())
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                return false;
            }
            ::Sleep(20);
        }
        return true;
    }

    PeerCountingRichEditBox^ CreateRichEditBox(Platform::String^ automationId)
    {
        auto richEditBox = ref new PeerCountingRichEditBox();
        richEditBox->Width = 500;
        xaml_automation::AutomationProperties::SetAutomationId(richEditBox, automationId);
        return richEditBox;
    }

    int ReadCreatedPeers(PeerCountingRichEditBox^ richEditBox)
    {
        int count = -1;
        RunOnUIThread([&]()
        {
            count = richEditBox->CreatedPeers;
        });
        return count;
    }

    void SetDocumentText(xaml_controls::RichEditBox^ richEditBox, const wchar_t* text)
    {
        bool set = false;
        RunOnUIThread([&]()
        {
            try
            {
                richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, ref new Platform::String(text));
                set = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"SetText failed: 0x%08x", e->HResult);
            }
        });
        VERIFY_IS_TRUE(set);
    }

    // The cursor XAML last set on the pointer source of the element's island; -1 when it is not a system cursor.
    int ReadIslandCursorShape(xaml::UIElement^ element)
    {
        int shape = -1;
        RunOnUIThread([&]()
        {
            auto source = Microsoft::UI::Input::InputPointerSource::GetForIsland(element->XamlRoot->ContentIsland);
            auto cursor = dynamic_cast<Microsoft::UI::Input::InputSystemCursor^>(source->Cursor);
            shape = cursor ? static_cast<int>(cursor->CursorShape) : -1;
        });
        return shape;
    }

    // Waits (bounded) for the island cursor to become the expected shape; logs the shape that was finally read.
    bool WaitForCursor(xaml::UIElement^ element, InputSystemCursorShape expected, const wchar_t* step)
    {
        TestServices::WindowHelper->WaitForIdle();
        int shape = -1;
        const bool matched = WaitUntil([&]()
        {
            shape = ReadIslandCursorShape(element);
            return shape == static_cast<int>(expected);
        }, std::chrono::seconds(2));
        LOG_OUTPUT(L"%s: cursor shape %d (expected %d).", step, shape, static_cast<int>(expected));
        return matched;
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichEditBox {

    bool RichEditBoxHostIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichEditBoxHostIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichEditBoxHostIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RichEditBoxHostIntegrationTests::VerifyTextChangeRaisesUiaTextChangedAndCreatesPeer()
    {
        TestCleanupWrapper cleanup;

        PeerCountingRichEditBox^ unobserved = nullptr;
        PeerCountingRichEditBox^ observed = nullptr;

        // Both boxes are in the tree before any UIA client listens, so neither is given a peer by tree changes.
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            unobserved = CreateRichEditBox(L"unobserved");
            observed = CreateRichEditBox(L"observed");
            panel->Children->Append(unobserved);
            panel->Children->Append(observed);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Without a UIA TextChanged listener, a text change creates no automation peer.");
        SetDocumentText(unobserved, L"before listening");
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, ReadCreatedPeers(unobserved));

        auto records = std::make_shared<TextChangedRecords>();
        wrl::ComPtr<TextChangedRecorder> recorder = wrl::Make<TextChangedRecorder>(records);
        wrl::ComPtr<IUIAutomation> automation;
        wrl::ComPtr<IUIAutomationElement> windowElement;
        bool registered = false;

        // Listen on the window root so that no RichEditBox is located (and given a peer) by the UIA client.
        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto manager = AutomationClient::AutomationClientManager::CreateAutomationClientManagerFromWindow();
            manager->GetAutomation(&automation);
            manager->GetCurrentUIAutomationElement(&windowElement);
            if (!automation || !windowElement)
            {
                return;
            }
            wrl::ComPtr<IUIAutomationCacheRequest> cacheRequest;
            VERIFY_SUCCEEDED(automation->CreateCacheRequest(&cacheRequest));
            VERIFY_SUCCEEDED(cacheRequest->AddProperty(UIA_AutomationIdPropertyId));
            VERIFY_SUCCEEDED(automation->AddAutomationEventHandler(UIA_Text_TextChangedEventId, windowElement.Get(), TreeScope_Subtree, cacheRequest.Get(), recorder.Get()));
            registered = true;
        });
        auto unregister = wil::scope_exit([&]()
        {
            if (registered)
            {
                UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
                {
                    const HRESULT hr = automation->RemoveAutomationEventHandler(UIA_Text_TextChangedEventId, windowElement.Get(), recorder.Get());
                    if (FAILED(hr))
                    {
                        LOG_OUTPUT(L"Removing the TextChanged handler failed: 0x%08x", hr);
                    }
                });
            }
        });
        VERIFY_IS_TRUE(registered);
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_ARE_EQUAL(0, ReadCreatedPeers(observed));

        LOG_OUTPUT(L"With a listener, the text change creates the peer and raises TextChanged from the changed RichEditBox.");
        SetDocumentText(observed, L"while listening");
        const bool raised = WaitUntil([records]()
        {
            const auto senders = CopySenders(records);
            return std::find(senders.begin(), senders.end(), std::wstring(L"observed")) != senders.end();
        });
        TestServices::WindowHelper->WaitForIdle();

        VERIFY_IS_TRUE(raised);
        VERIFY_ARE_EQUAL(1, ReadCreatedPeers(observed));
        for (const auto& sender : CopySenders(records))
        {
            LOG_OUTPUT(L"TextChanged from '%s'", sender.c_str());
            VERIFY_ARE_EQUAL(std::wstring(L"observed"), sender);
        }
    }

    void RichEditBoxHostIntegrationTests::VerifyHyperlinkCursorFollowsReadOnlyAndCtrlState()
    {
        TestCleanupWrapper cleanup;

        // A file: link is never launched (the launcher drops file: and res: URIs); the test only hovers it anyway.
        const std::wstring linkText = L"file:///C:/Windows/win.ini";
        xaml_controls::RichEditBox^ editable = nullptr;
        xaml_controls::RichEditBox^ readOnly = nullptr;
        auto pointerMoves = std::make_shared<std::atomic<int>>(0);
        auto keyDowns = std::make_shared<std::atomic<int>>(0);
        auto keyUps = std::make_shared<std::atomic<int>>(0);
        bool linkSet = false;

        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            editable = CreateRichEditBox(L"editable");
            readOnly = CreateRichEditBox(L"readOnly");
            for (auto richEditBox : { editable, readOnly })
            {
                // Zero padding and border put line 1 (the link) at y 0-40 and line 2 (plain text) at y 40-80.
                richEditBox->FontSize = 30;
                richEditBox->Padding = xaml::ThicknessHelper::FromUniformLength(0);
                richEditBox->BorderThickness = xaml::ThicknessHelper::FromUniformLength(0);
                richEditBox->AddHandler(xaml::UIElement::PointerMovedEvent, ref new xaml_input::PointerEventHandler(
                    [pointerMoves](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++(*pointerMoves); }), true);
                richEditBox->AddHandler(xaml::UIElement::KeyDownEvent, ref new xaml_input::KeyEventHandler(
                    [keyDowns](Platform::Object^, xaml_input::KeyRoutedEventArgs^) { ++(*keyDowns); }), true);
                richEditBox->AddHandler(xaml::UIElement::KeyUpEvent, ref new xaml_input::KeyEventHandler(
                    [keyUps](Platform::Object^, xaml_input::KeyRoutedEventArgs^) { ++(*keyUps); }), true);
                panel->Children->Append(richEditBox);
            }
            try
            {
                for (auto richEditBox : { editable, readOnly })
                {
                    richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, ref new Platform::String((linkText + L"\rplain text").c_str()));
                    richEditBox->Document->GetRange(0, static_cast<int>(linkText.size()))->Link = ref new Platform::String((L"\"" + linkText + L"\"").c_str());
                }
                linkSet = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Creating the link failed: 0x%08x", e->HResult);
            }
            readOnly->IsReadOnly = true;
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(linkSet);

        FocusTestHelper::EnsureFocus(editable, xaml::FocusState::Keyboard, 3);

        auto pointAt = [](xaml_controls::RichEditBox^ richEditBox, float x, float y)
        {
            wf::Point point;
            RunOnUIThread([&]()
            {
                point = richEditBox->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y));
            });
            return point;
        };
        auto moveTo = [pointerMoves](wf::Point point)
        {
            const int before = pointerMoves->load();
            TestServices::InputHelper->MoveMouse(point);
            VERIFY_IS_TRUE(WaitUntil([pointerMoves, before]() { return pointerMoves->load() > before; }));
        };
        bool ctrlDown = false;
        auto releaseCtrl = wil::scope_exit([&]()
        {
            if (ctrlDown)
            {
                try
                {
                    TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrlscan");
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing Ctrl during cleanup failed.");
                }
            }
        });
        auto pressCtrl = [&](bool down)
        {
            auto counter = down ? keyDowns : keyUps;
            const int before = counter->load();
            ctrlDown = down;
            TestServices::KeyboardHelper->PressKeySequence(down ? L"$d$_ctrlscan" : L"$u$_ctrlscan");
            VERIFY_IS_TRUE(WaitUntil([counter, before]() { return counter->load() > before; }));
        };

        auto expectCursor = [](xaml::UIElement^ element, InputSystemCursorShape expected, const wchar_t* step)
        {
            VERIFY_IS_TRUE(WaitForCursor(element, expected, step));
        };

        // Each move changes both coordinates: links entered straight from below at the same x were not reliably
        // reported by the text services on the VM.
        using Shape = InputSystemCursorShape;
        moveTo(pointAt(editable, 60, 60));
        expectCursor(editable, Shape::IBeam, L"Editable, plain text");
        moveTo(pointAt(editable, 40, 20));
        expectCursor(editable, Shape::IBeam, L"Editable, link without Ctrl");
        moveTo(pointAt(editable, 60, 60));
        expectCursor(editable, Shape::IBeam, L"Editable, left the link");
        pressCtrl(true);
        expectCursor(editable, Shape::IBeam, L"Editable, plain text, Ctrl pressed");
        moveTo(pointAt(editable, 100, 20));
        expectCursor(editable, Shape::Arrow, L"Editable, moved onto the link with Ctrl held");
        pressCtrl(false);
        expectCursor(editable, Shape::IBeam, L"Editable, link, Ctrl released");
        pressCtrl(true);
        expectCursor(editable, Shape::Arrow, L"Editable, link, Ctrl pressed without moving");
        moveTo(pointAt(editable, 60, 60));
        expectCursor(editable, Shape::IBeam, L"Editable, left the link with Ctrl held");
        pressCtrl(false);
        pressCtrl(true);
        expectCursor(editable, Shape::IBeam, L"Editable, plain text after leaving the link, Ctrl pressed");
        pressCtrl(false);

        // Read-only: a plain click navigates, so the link shows the arrow without Ctrl and keeps it when Ctrl is released.
        FocusTestHelper::EnsureFocus(readOnly, xaml::FocusState::Keyboard, 3);
        moveTo(pointAt(readOnly, 60, 60));
        expectCursor(readOnly, Shape::IBeam, L"Read-only, plain text");
        moveTo(pointAt(readOnly, 40, 20));
        expectCursor(readOnly, Shape::Arrow, L"Read-only, link without Ctrl");
        moveTo(pointAt(readOnly, 60, 60));
        expectCursor(readOnly, Shape::IBeam, L"Read-only, left the link");
        pressCtrl(true);
        expectCursor(readOnly, Shape::IBeam, L"Read-only, plain text, Ctrl pressed");
        moveTo(pointAt(readOnly, 100, 20));
        expectCursor(readOnly, Shape::Arrow, L"Read-only, moved onto the link with Ctrl held");
        pressCtrl(false);
        expectCursor(readOnly, Shape::Arrow, L"Read-only, link, Ctrl released");
        moveTo(pointAt(readOnly, 60, 60));
        expectCursor(readOnly, Shape::IBeam, L"Read-only, left the link again");
    }

    void RichEditBoxHostIntegrationTests::VerifyFileSchemeLinkActivationIsNotLaunched()
    {
        TestCleanupWrapper cleanup;

        // The launcher drops file: and res: URIs, so activating this link must never open another application.
        const std::wstring linkText = L"file:///C:/Windows/win.ini";
        const int linkLength = static_cast<int>(linkText.size());
        xaml_controls::RichEditBox^ editable = nullptr;
        xaml_controls::RichEditBox^ readOnly = nullptr;
        auto pointerMoves = std::make_shared<std::atomic<int>>(0);
        auto pointerReleases = std::make_shared<std::atomic<int>>(0);
        auto keyUps = std::make_shared<std::atomic<int>>(0);
        bool linkSet = false;

        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(800, 600), 1.0f);
        RunOnUIThread([&]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            panel->VerticalAlignment = xaml::VerticalAlignment::Top;
            editable = CreateRichEditBox(L"editable");
            readOnly = CreateRichEditBox(L"readOnly");
            for (auto richEditBox : { editable, readOnly })
            {
                // Zero padding and border put line 1 (the link) at y 0-40 and line 2 (plain text) at y 40-80.
                richEditBox->FontSize = 30;
                richEditBox->Padding = xaml::ThicknessHelper::FromUniformLength(0);
                richEditBox->BorderThickness = xaml::ThicknessHelper::FromUniformLength(0);
                richEditBox->AddHandler(xaml::UIElement::PointerMovedEvent, ref new xaml_input::PointerEventHandler(
                    [pointerMoves](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++(*pointerMoves); }), true);
                richEditBox->AddHandler(xaml::UIElement::PointerReleasedEvent, ref new xaml_input::PointerEventHandler(
                    [pointerReleases](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++(*pointerReleases); }), true);
                richEditBox->AddHandler(xaml::UIElement::KeyUpEvent, ref new xaml_input::KeyEventHandler(
                    [keyUps](Platform::Object^, xaml_input::KeyRoutedEventArgs^) { ++(*keyUps); }), true);
                panel->Children->Append(richEditBox);
            }
            try
            {
                for (auto richEditBox : { editable, readOnly })
                {
                    richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, ref new Platform::String((linkText + L"\rplain text").c_str()));
                    richEditBox->Document->GetRange(0, linkLength)->Link = ref new Platform::String((L"\"" + linkText + L"\"").c_str());
                }
                linkSet = true;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Creating the link failed: 0x%08x", e->HResult);
            }
            readOnly->IsReadOnly = true;
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(linkSet);

        auto readText = [](xaml_controls::RichEditBox^ richEditBox)
        {
            std::wstring text;
            RunOnUIThread([&]()
            {
                Platform::String^ value = nullptr;
                richEditBox->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &value);
                text = value ? value->Data() : L"";
            });
            return text;
        };
        auto readSelection = [](xaml_controls::RichEditBox^ richEditBox)
        {
            std::pair<int, int> selection{ -1, -1 };
            RunOnUIThread([&]()
            {
                selection.first = richEditBox->Document->Selection->StartPosition;
                selection.second = richEditBox->Document->Selection->EndPosition;
            });
            LOG_OUTPUT(L"Selection %d-%d", selection.first, selection.second);
            return selection;
        };
        auto pointAt = [](xaml_controls::RichEditBox^ richEditBox, float x, float y)
        {
            wf::Point point;
            RunOnUIThread([&]()
            {
                point = richEditBox->TransformToVisual(nullptr)->TransformPoint(wf::Point(x, y));
            });
            return point;
        };
        // Links entered straight from below at the same x were not reliably reported by the text services on the VM,
        // so every hover changes both coordinates before the click. An arrow cursor proves the hover reached the link
        // handling before a navigating click (read-only, or Ctrl held); the I-beam is also shown over plain text, so for an
        // editing click it only rules out navigation and the caret position checked afterwards proves the click hit the link.
        auto hoverAndClick = [&](xaml_controls::RichEditBox^ richEditBox, float x, InputSystemCursorShape expectedCursor, const wchar_t* step)
        {
            int before = pointerMoves->load();
            TestServices::InputHelper->MoveMouse(pointAt(richEditBox, x + 20, 60));
            VERIFY_IS_TRUE(WaitUntil([&]() { return pointerMoves->load() > before; }));
            before = pointerMoves->load();
            TestServices::InputHelper->MoveMouse(pointAt(richEditBox, x, 20));
            VERIFY_IS_TRUE(WaitUntil([&]() { return pointerMoves->load() > before; }));
            VERIFY_IS_TRUE(WaitForCursor(richEditBox, expectedCursor, step));
            const int releases = pointerReleases->load();
            TestServices::InputHelper->LeftMouseClick(pointAt(richEditBox, x, 20));
            VERIFY_IS_TRUE(WaitUntil([&]() { return pointerReleases->load() > releases; }));
            TestServices::WindowHelper->WaitForIdle();
        };
        const HWND foreground = ::GetForegroundWindow();
        VERIFY_IS_NOT_NULL(foreground);
        // A launched handler (Notepad for win.ini) would take the foreground; give it time before checking.
        auto verifyNotLaunched = [&](xaml_controls::RichEditBox^ richEditBox, const std::wstring& expectedText, const wchar_t* step)
        {
            ::Sleep(1000);
            TestServices::WindowHelper->WaitForIdle();
            xaml::FocusState focusState = xaml::FocusState::Unfocused;
            RunOnUIThread([&]() { focusState = richEditBox->FocusState; });
            const std::wstring text = readText(richEditBox);
            LOG_OUTPUT(L"%s: focus state %d, text '%s'.", step, static_cast<int>(focusState), text.c_str());
            VERIFY_ARE_EQUAL(foreground, ::GetForegroundWindow());
            VERIFY_ARE_NOT_EQUAL(static_cast<int>(xaml::FocusState::Unfocused), static_cast<int>(focusState));
            VERIFY_ARE_EQUAL(expectedText, text);
        };

        const std::wstring initialText = readText(editable);
        // The story text also holds the link's hidden field instruction; the visible link text is its last occurrence.
        const size_t displayStart = initialText.rfind(linkText);
        LOG_OUTPUT(L"Document text '%s' (%d characters), visible link at %d.", initialText.c_str(), static_cast<int>(initialText.size()), static_cast<int>(displayStart));
        VERIFY_ARE_NOT_EQUAL(std::wstring::npos, displayStart);
        const int linkStart = static_cast<int>(displayStart);
        const int linkEnd = linkStart + linkLength;

        FocusTestHelper::EnsureFocus(editable, xaml::FocusState::Keyboard, 3);
        RunOnUIThread([&]() { editable->Document->Selection->SetRange(linkEnd + 3, linkEnd + 3); });

        LOG_OUTPUT(L"Editable: a plain click on the link edits like any click and places the caret inside the link.");
        hoverAndClick(editable, 40, InputSystemCursorShape::IBeam, L"Editable, over the link without Ctrl");
        verifyNotLaunched(editable, initialText, L"Editable, plain click");
        const auto afterClick = readSelection(editable);
        VERIFY_ARE_EQUAL(afterClick.first, afterClick.second);
        VERIFY_IS_GREATER_THAN(afterClick.first, linkStart);
        VERIFY_IS_LESS_THAN(afterClick.first, linkEnd);

        LOG_OUTPUT(L"Editable: Ctrl+click activates the link.");
        {
            bool ctrlDown = true;
            auto releaseCtrl = wil::scope_exit([&]()
            {
                if (ctrlDown)
                {
                    try { TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrlscan"); } catch (...) {}
                }
            });
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_ctrlscan");
            hoverAndClick(editable, 100, InputSystemCursorShape::Arrow, L"Editable, over the link with Ctrl held");
            const int before = keyUps->load();
            ctrlDown = false;
            TestServices::KeyboardHelper->PressKeySequence(L"$u$_ctrlscan");
            VERIFY_IS_TRUE(WaitUntil([&]() { return keyUps->load() > before; }));
        }
        verifyNotLaunched(editable, initialText, L"Editable, Ctrl+click");

        LOG_OUTPUT(L"Editable: Enter with the caret inside the link activates it from the keyboard.");
        RunOnUIThread([&]() { editable->Document->Selection->SetRange(linkStart + 5, linkStart + 5); });
        {
            const int before = keyUps->load();
            TestServices::KeyboardHelper->Enter();
            VERIFY_IS_TRUE(WaitUntil([&]() { return keyUps->load() > before; }));
        }
        // The text services report Enter inside a link as a link activation, which the RichEditBox handles instead of
        // starting a new paragraph.
        verifyNotLaunched(editable, initialText, L"Editable, Enter in the link");

        LOG_OUTPUT(L"Read-only: a plain click activates the link.");
        FocusTestHelper::EnsureFocus(readOnly, xaml::FocusState::Keyboard, 3);
        hoverAndClick(readOnly, 40, InputSystemCursorShape::Arrow, L"Read-only, over the link");
        verifyNotLaunched(readOnly, initialText, L"Read-only, click");
    }

} } } } } }
