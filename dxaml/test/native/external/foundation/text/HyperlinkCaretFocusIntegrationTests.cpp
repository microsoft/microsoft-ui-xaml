// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "HyperlinkCaretFocusIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include "AccessKeyTestHelper.h"
#include "TextIntegrationTestHelpers.h"

#include <functional>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        // E_DO_INVALID_CONTENT: a Hyperlink accepts only an empty inline collection of its own.
        const HRESULT c_invalidContent = static_cast<HRESULT>(0x800F0904);

        using TextIntegrationTestHelpers::MakeRun;

        xaml_docs::Hyperlink^ MakeLink(Platform::String^ text)
        {
            auto link = ref new xaml_docs::Hyperlink();
            link->Inlines->Append(MakeRun(text));
            return link;
        }

        // Sets the process-wide caret browsing mode and turns it off again (the neighbors' baseline) when destroyed.
        class CaretBrowsingMode
        {
        public:
            explicit CaretBrowsingMode(bool enable)
            {
                Set(enable);
            }

            void Set(bool enable)
            {
                TestServices::WindowHelper->SetCaretBrowsingModeGlobal(enable, false);
            }

            ~CaretBrowsingMode()
            {
                try
                {
                    TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
                }
                catch (...)
                {
                }
            }

            CaretBrowsingMode(const CaretBrowsingMode&) = delete;
            CaretBrowsingMode& operator=(const CaretBrowsingMode&) = delete;
        };

        struct Selection
        {
            int start;
            int end;
        };

        // A text element showing "abc <hyperlink>link</hyperlink> def". 'select' and 'read' must be called on the UI
        // thread; for a RichTextBlockOverflow they use the RichTextBlock that owns the selection.
        struct LinkHost
        {
            const wchar_t* name;
            xaml_docs::Run^ before;
            xaml_docs::Hyperlink^ link;
            xaml_docs::Run^ after;
            std::function<void(xaml_docs::TextPointer^, xaml_docs::TextPointer^)> select;
            std::function<Selection()> read;
        };

        enum class Position
        {
            BeforeLink,     // between 'a' and 'b'
            InsideLink,     // between "li" and "nk"
            LinkEnd,        // the hyperlink's ContentEnd
            AfterLink,      // between " d" and "ef"
        };

        // Must be called on the UI thread.
        xaml_docs::TextPointer^ GetPosition(const LinkHost& host, Position position)
        {
            switch (position)
            {
            case Position::BeforeLink:
                return host.before->ContentStart->GetPositionAtOffset(1, xaml_docs::LogicalDirection::Forward);
            case Position::InsideLink:
                return safe_cast<xaml_docs::Run^>(host.link->Inlines->GetAt(0))->ContentStart->GetPositionAtOffset(2, xaml_docs::LogicalDirection::Forward);
            case Position::LinkEnd:
                return host.link->ContentEnd;
            default:
                return host.after->ContentStart->GetPositionAtOffset(2, xaml_docs::LogicalDirection::Forward);
            }
        }

        // Selects [start, end] while the button has focus, then gives the hyperlink keyboard focus. Returns the
        // selection that was set and the selection after the hyperlink got focus.
        std::pair<Selection, Selection> FocusLinkWithSelection(const LinkHost& host, xaml_controls::Button^ button, Position start, Position end)
        {
            FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
            Selection selected = { -1, -1 };
            RunOnUIThread([&]()
            {
                host.select(GetPosition(host, start), GetPosition(host, end));
                selected = host.read();
            });
            TestServices::WindowHelper->WaitForIdle();
            FocusTestHelper::EnsureFocus(host.link, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            Selection focused = { -1, -1 };
            RunOnUIThread([&]()
            {
                focused = host.read();
            });
            return { selected, focused };
        }

        void VerifySelection(const Selection& expected, const Selection& actual, const wchar_t* hostName, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s, %s: selection %d..%d, expected %d..%d", hostName, what, actual.start, actual.end, expected.start, expected.end);
            VERIFY_ARE_EQUAL(expected.start, actual.start, what);
            VERIFY_ARE_EQUAL(expected.end, actual.end, what);
        }
    }

    bool HyperlinkCaretFocusIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool HyperlinkCaretFocusIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool HyperlinkCaretFocusIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Catches a caret move that ignores the caret browsing setting or also runs on LostFocus, a missing or wrong caret
    // move for one of the three text owners (the overflow must move its RichTextBlock's selection), an "outside the
    // hyperlink" check that misses a selection that only starts or only ends outside, treats ContentEnd as outside, or
    // compares against the wrong end, and a move that does not collapse the selection at the hyperlink's ContentStart.
    void HyperlinkCaretFocusIntegrationTests::VerifyCaretBrowsingFocusMovesCaretToHyperlink()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::RichTextBlock^ master = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        std::vector<LinkHost> hosts;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    hosts.clear();
                    overflow = nullptr;
                    master = nullptr;
                    button = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            root->VerticalAlignment = xaml::VerticalAlignment::Top;
            button = ref new xaml_controls::Button();
            button->Content = L"Other";
            root->Children->Append(button);

            auto makeHost = [](const wchar_t* name, xaml_docs::InlineCollection^ inlines)
            {
                LinkHost host;
                host.name = name;
                host.before = MakeRun(L"abc ");
                host.link = MakeLink(L"link");
                host.after = MakeRun(L" def");
                inlines->Append(host.before);
                inlines->Append(host.link);
                inlines->Append(host.after);
                return host;
            };

            auto textBlock = ref new xaml_controls::TextBlock();
            textBlock->IsTextSelectionEnabled = true;
            textBlock->FontSize = 20;
            LinkHost textBlockHost = makeHost(L"TextBlock", textBlock->Inlines);
            textBlockHost.select = [textBlock](xaml_docs::TextPointer^ start, xaml_docs::TextPointer^ end) { textBlock->Select(start, end); };
            textBlockHost.read = [textBlock]() { return Selection{ textBlock->SelectionStart->Offset, textBlock->SelectionEnd->Offset }; };
            root->Children->Append(textBlock);

            auto richTextBlock = ref new xaml_controls::RichTextBlock();
            richTextBlock->IsTextSelectionEnabled = true;
            richTextBlock->FontSize = 20;
            auto paragraph = ref new xaml_docs::Paragraph();
            richTextBlock->Blocks->Append(paragraph);
            LinkHost richTextBlockHost = makeHost(L"RichTextBlock", paragraph->Inlines);
            richTextBlockHost.select = [richTextBlock](xaml_docs::TextPointer^ start, xaml_docs::TextPointer^ end) { richTextBlock->Select(start, end); };
            richTextBlockHost.read = [richTextBlock]() { return Selection{ richTextBlock->SelectionStart->Offset, richTextBlock->SelectionEnd->Offset }; };
            root->Children->Append(richTextBlock);

            // Consolas with a fixed 30 px line height: the RichTextBlock shows exactly its first paragraph, and the
            // paragraph with the hyperlink is displayed by the overflow.
            master = ref new xaml_controls::RichTextBlock();
            master->IsTextSelectionEnabled = true;
            master->Width = 300;
            master->Height = 45;
            master->FontSize = 20;
            master->FontFamily = ref new xaml_media::FontFamily(L"Consolas");
            master->LineStackingStrategy = xaml::LineStackingStrategy::BlockLineHeight;
            master->LineHeight = 30;
            master->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            auto first = ref new xaml_docs::Paragraph();
            first->Inlines->Append(MakeRun(L"first line"));
            auto second = ref new xaml_docs::Paragraph();
            master->Blocks->Append(first);
            master->Blocks->Append(second);
            LinkHost overflowHost = makeHost(L"RichTextBlockOverflow", second->Inlines);
            auto masterBlock = master;
            overflowHost.select = [masterBlock](xaml_docs::TextPointer^ start, xaml_docs::TextPointer^ end) { masterBlock->Select(start, end); };
            overflowHost.read = [masterBlock]() { return Selection{ masterBlock->SelectionStart->Offset, masterBlock->SelectionEnd->Offset }; };
            overflow = ref new xaml_controls::RichTextBlockOverflow();
            overflow->Width = 300;
            overflow->Height = 60;
            overflow->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            master->OverflowContentTarget = overflow;
            root->Children->Append(master);
            root->Children->Append(overflow);

            hosts.push_back(textBlockHost);
            hosts.push_back(richTextBlockHost);
            hosts.push_back(overflowHost);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        bool hasOverflow = false;
        int overflowStart = 0;
        int overflowLinkStart = 0;
        RunOnUIThread([&]()
        {
            hasOverflow = master->HasOverflowContent;
            overflowStart = overflow->ContentStart->Offset;
            overflowLinkStart = hosts[2].link->ContentStart->Offset;
        });
        LOG_OUTPUT(L"Overflow content starts at %d, its hyperlink at %d", overflowStart, overflowLinkStart);
        VERIFY_IS_TRUE(hasOverflow);
        VERIFY_IS_GREATER_THAN(overflowLinkStart, overflowStart, L"The hyperlink is displayed by the overflow");

        for (const LinkHost& host : hosts)
        {
            int linkStart = 0;
            int linkEnd = 0;
            Selection beforeLink = {};
            Selection insideLink = {};
            Selection afterLink = {};
            RunOnUIThread([&]()
            {
                linkStart = host.link->ContentStart->Offset;
                linkEnd = host.link->ContentEnd->Offset;
                const int b = GetPosition(host, Position::BeforeLink)->Offset;
                const int i = GetPosition(host, Position::InsideLink)->Offset;
                const int a = GetPosition(host, Position::AfterLink)->Offset;
                beforeLink = { b, b };
                insideLink = { i, i };
                afterLink = { a, a };
            });
            LOG_OUTPUT(L"%s: hyperlink %d..%d, positions before %d, inside %d, after %d", host.name, linkStart, linkEnd, beforeLink.start, insideLink.start, afterLink.start);
            VERIFY_IS_LESS_THAN(beforeLink.start, linkStart);
            VERIFY_IS_TRUE(insideLink.start > linkStart && insideLink.start < linkEnd, L"The inside position is strictly inside the hyperlink");
            VERIFY_IS_GREATER_THAN(afterLink.start, linkEnd);
            const Selection atLinkStart = { linkStart, linkStart };
            const Selection atLinkEnd = { linkEnd, linkEnd };

            // Caret browsing off (set explicitly, not assumed from the machine): focusing the hyperlink leaves the
            // caret alone.
            CaretBrowsingMode caretBrowsing(false);
            auto result = FocusLinkWithSelection(host, button, Position::BeforeLink, Position::BeforeLink);
            VerifySelection(beforeLink, result.first, host.name, L"caret browsing off, caret set before the hyperlink");
            VerifySelection(beforeLink, result.second, host.name, L"caret browsing off, after focusing the hyperlink");

            caretBrowsing.Set(true);

            result = FocusLinkWithSelection(host, button, Position::BeforeLink, Position::BeforeLink);
            VerifySelection(beforeLink, result.first, host.name, L"caret set before the hyperlink");
            VerifySelection(atLinkStart, result.second, host.name, L"caret before the hyperlink moves to its start");

            result = FocusLinkWithSelection(host, button, Position::AfterLink, Position::AfterLink);
            VerifySelection(afterLink, result.first, host.name, L"caret set after the hyperlink");
            VerifySelection(atLinkStart, result.second, host.name, L"caret after the hyperlink moves to its start");

            result = FocusLinkWithSelection(host, button, Position::InsideLink, Position::InsideLink);
            VerifySelection(insideLink, result.first, host.name, L"caret set inside the hyperlink");
            VerifySelection(insideLink, result.second, host.name, L"caret inside the hyperlink stays");

            result = FocusLinkWithSelection(host, button, Position::LinkEnd, Position::LinkEnd);
            VerifySelection(atLinkEnd, result.first, host.name, L"caret set at the hyperlink's ContentEnd");
            VerifySelection(atLinkEnd, result.second, host.name, L"caret at the hyperlink's ContentEnd stays");

            result = FocusLinkWithSelection(host, button, Position::BeforeLink, Position::InsideLink);
            VerifySelection(Selection{ beforeLink.start, insideLink.start }, result.first, host.name, L"selection from before into the hyperlink");
            VerifySelection(atLinkStart, result.second, host.name, L"selection starting before the hyperlink collapses to its start");

            result = FocusLinkWithSelection(host, button, Position::InsideLink, Position::AfterLink);
            VerifySelection(Selection{ insideLink.start, afterLink.start }, result.first, host.name, L"selection from the hyperlink to after it");
            VerifySelection(atLinkStart, result.second, host.name, L"selection ending after the hyperlink collapses to its start");

            // The hyperlink still has focus: losing it does not move a caret that is outside the hyperlink.
            Selection beforeBlur = {};
            RunOnUIThread([&]()
            {
                host.select(GetPosition(host, Position::BeforeLink), GetPosition(host, Position::BeforeLink));
                beforeBlur = host.read();
            });
            TestServices::WindowHelper->WaitForIdle();
            VerifySelection(beforeLink, beforeBlur, host.name, L"caret set before the hyperlink while it has focus");
            FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            Selection afterBlur = {};
            RunOnUIThread([&]()
            {
                afterBlur = host.read();
            });
            VerifySelection(beforeLink, afterBlur, host.name, L"losing focus does not move the caret");
        }
    }

    // Catches a hyperlink that is not added to the active access key scope when it enters the tree (it would then
    // get no AccessKeyDisplayRequested and its key would not click it), and one that is added while the mode is off.
    void HyperlinkCaretFocusIntegrationTests::VerifyHyperlinkAddedDuringAccessKeyModeIsInvokable()
    {
        TestCleanupWrapper cleanup;
        using namespace ::Microsoft::UI::Xaml::Tests::AccessKeys;

        auto shown = std::make_shared<Event>();
        auto clicked = std::make_shared<Event>();
        auto lateShown = std::make_shared<Event>();
        auto buttonShown = std::make_shared<Event>();
        auto shownRegistration = CreateSafeEventRegistration(xaml_docs::TextElement, AccessKeyDisplayRequested);
        auto lateShownRegistration = CreateSafeEventRegistration(xaml_docs::TextElement, AccessKeyDisplayRequested);
        auto clickRegistration = CreateSafeEventRegistration(xaml_docs::Hyperlink, Click);
        auto buttonShownRegistration = CreateSafeEventRegistration(xaml::UIElement, AccessKeyDisplayRequested);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::Button^ button = nullptr;
        xaml_controls::TextBlock^ linkBlock = nullptr;
        xaml_docs::Hyperlink^ link = nullptr;
        xaml_controls::TextBlock^ lateLinkBlock = nullptr;
        xaml_docs::Hyperlink^ lateLink = nullptr;
        bool keyTipsWereEnabled = true;
        auto restore = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    xaml_input::AccessKeyManager::AreKeyTipsEnabled = keyTipsWereEnabled;
                    if (shownRegistration.IsAttached())
                    {
                        shownRegistration.Detach();
                    }
                    if (lateShownRegistration.IsAttached())
                    {
                        lateShownRegistration.Detach();
                    }
                    if (clickRegistration.IsAttached())
                    {
                        clickRegistration.Detach();
                    }
                    if (buttonShownRegistration.IsAttached())
                    {
                        buttonShownRegistration.Detach();
                    }
                    lateLink = nullptr;
                    lateLinkBlock = nullptr;
                    link = nullptr;
                    linkBlock = nullptr;
                    button = nullptr;
                    root = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            root = ref new xaml_controls::StackPanel();
            // The button keeps an access key in the tree so that Alt enters access key display mode.
            button = ref new xaml_controls::Button();
            button->Content = L"Button";
            button->AccessKey = L"B";
            button->ExitDisplayModeOnAccessKeyInvoked = false;
            root->Children->Append(button);

            linkBlock = ref new xaml_controls::TextBlock();
            link = MakeLink(L"go");
            link->AccessKey = L"H";
            link->ExitDisplayModeOnAccessKeyInvoked = false;
            linkBlock->Inlines->Append(link);

            lateLinkBlock = ref new xaml_controls::TextBlock();
            lateLink = MakeLink(L"late");
            lateLink->AccessKey = L"J";
            lateLinkBlock->Inlines->Append(lateLink);

            shownRegistration.Attach(link, ref new wf::TypedEventHandler<xaml_docs::TextElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^>(
                [shown](xaml_docs::TextElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^) { shown->Set(); }));
            lateShownRegistration.Attach(lateLink, ref new wf::TypedEventHandler<xaml_docs::TextElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^>(
                [lateShown](xaml_docs::TextElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^) { lateShown->Set(); }));
            clickRegistration.Attach(link, ref new wf::TypedEventHandler<xaml_docs::Hyperlink^, xaml_docs::HyperlinkClickEventArgs^>(
                [clicked](xaml_docs::Hyperlink^, xaml_docs::HyperlinkClickEventArgs^) { clicked->Set(); }));
            buttonShownRegistration.Attach(button, ref new wf::TypedEventHandler<xaml::UIElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^>(
                [buttonShown](xaml::UIElement^, xaml_input::AccessKeyDisplayRequestedEventArgs^) { buttonShown->Set(); }));

            keyTipsWereEnabled = xaml_input::AccessKeyManager::AreKeyTipsEnabled;
            xaml_input::AccessKeyManager::AreKeyTipsEnabled = false;
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        FocusTestHelper::EnsureFocus(button, xaml::FocusState::Programmatic);

        {
            // EnableAccessKeyMode skips its display-mode check in WPF hosting (known Alt issue), so the precondition
            // that the mode is active is the button's AccessKeyDisplayRequested rather than IsDisplayModeEnabled.
            EnableAccessKeyMode accessKeyMode;
            VERIFY_IS_TRUE(buttonShown->WaitForNoThrow(), L"Access key display mode is active: the button shows its access key");
            VERIFY_IS_FALSE(shown->HasFired(), L"The hyperlink is not in the tree yet");

            RunOnUIThread([&]()
            {
                root->Children->Append(linkBlock);
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(shown->WaitForNoThrow(), L"The hyperlink that entered the tree shows its access key");

            TestServices::KeyboardHelper->PressKeySequence(L"h");
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_TRUE(clicked->WaitForNoThrow(), L"Its access key clicks the hyperlink");
        }

        bool displayModeAfterExit = true;
        RunOnUIThread([&]()
        {
            displayModeAfterExit = xaml_input::AccessKeyManager::IsDisplayModeEnabled;
        });
        VERIFY_IS_FALSE(displayModeAfterExit);
        RunOnUIThread([&]()
        {
            root->Children->Append(lateLinkBlock);
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_FALSE(lateShown->WaitForNoThrow(std::chrono::milliseconds(1000)), L"A hyperlink added after the mode ended shows no access key");
    }

    // Catches a Hyperlink that accepts a null or non-empty inline collection (it only supports its own Runs), one that
    // loses its content when the assignment is rejected, and one that rejects its own empty collection.
    void HyperlinkCaretFocusIntegrationTests::VerifyHyperlinkInlinesSetterRejectsNullAndNonEmptyCollections()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_docs::Hyperlink^ link = nullptr;
        xaml_docs::Hyperlink^ emptyLink = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    emptyLink = nullptr;
                    link = nullptr;
                    textBlock = nullptr;
                });
            }
            catch (...)
            {
            }
        });

        RunOnUIThread([&]()
        {
            textBlock = ref new xaml_controls::TextBlock();
            link = MakeLink(L"abc");
            emptyLink = ref new xaml_docs::Hyperlink();
            textBlock->Inlines->Append(link);
            textBlock->Inlines->Append(emptyLink);
            TestServices::WindowHelper->WindowContent = textBlock;
        });
        TestServices::WindowHelper->WaitForIdle();

        struct Content
        {
            unsigned int count;
            std::wstring text;
        };
        auto readContent = [&]()
        {
            // Called on the UI thread.
            Content content = { link->Inlines->Size, std::wstring() };
            if (content.count > 0)
            {
                auto run = dynamic_cast<xaml_docs::Run^>(link->Inlines->GetAt(0));
                content.text = run ? std::wstring(run->Text->Data()) : std::wstring(L"<not a Run>");
            }
            return content;
        };

        HRESULT nullResult = S_OK;
        HRESULT nonEmptyResult = S_OK;
        HRESULT ownEmptyResult = E_FAIL;
        Content afterNull = {};
        Content afterNonEmpty = {};
        RunOnUIThread([&]()
        {
            try
            {
                link->Inlines = nullptr;
            }
            catch (Platform::Exception^ e)
            {
                nullResult = e->HResult;
            }
            afterNull = readContent();

            auto span = ref new xaml_docs::Span();
            span->Inlines->Append(MakeRun(L"x"));
            try
            {
                link->Inlines = span->Inlines;
            }
            catch (Platform::Exception^ e)
            {
                nonEmptyResult = e->HResult;
            }
            afterNonEmpty = readContent();

            try
            {
                emptyLink->Inlines = emptyLink->Inlines;
                ownEmptyResult = S_OK;
            }
            catch (Platform::Exception^ e)
            {
                ownEmptyResult = e->HResult;
            }
        });
        LOG_OUTPUT(L"null: 0x%08x (%u inlines, '%s'), non-empty collection: 0x%08x (%u inlines, '%s'), own empty collection: 0x%08x",
            static_cast<unsigned int>(nullResult), afterNull.count, afterNull.text.c_str(), static_cast<unsigned int>(nonEmptyResult),
            afterNonEmpty.count, afterNonEmpty.text.c_str(), static_cast<unsigned int>(ownEmptyResult));
        VERIFY_ARE_EQUAL(c_invalidContent, nullResult);
        VERIFY_ARE_EQUAL(1u, afterNull.count);
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), afterNull.text);
        VERIFY_ARE_EQUAL(c_invalidContent, nonEmptyResult);
        VERIFY_ARE_EQUAL(1u, afterNonEmpty.count);
        VERIFY_ARE_EQUAL(std::wstring(L"abc"), afterNonEmpty.text);
        VERIFY_ARE_EQUAL(S_OK, ownEmptyResult, L"A hyperlink accepts its own empty collection");
    }

} } } } } }
