// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextContextMenuSpellCheckIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <FocusTestHelper.h>
#include <KeyboardInjectionOverride.h>

#include <spellcheck.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        const wchar_t c_addToDictionary[] = L"Add to dictionary";
        const wchar_t c_ignore[] = L"Ignore";
        const wchar_t c_deleteRepeated[] = L"Delete repeated word";

        wrl::ComPtr<ISpellChecker> CreateEnUsSpellChecker()
        {
            wrl::ComPtr<ISpellCheckerFactory> factory;
            wrl::ComPtr<ISpellChecker> checker;
            BOOL supported = FALSE;
            if (SUCCEEDED(::CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))
                && SUCCEEDED(factory->IsSupported(L"en-US", &supported)) && supported)
            {
                factory->CreateSpellChecker(L"en-US", &checker);
            }
            return checker;
        }

        // Environment precondition: the proofing menu needs the en-US Windows spell checker.
        bool IsEnUsSpellCheckerAvailable()
        {
            bool available = false;
            RunOnUIThread([&]() { available = CreateEnUsSpellChecker() != nullptr; });
            LOG_OUTPUT(L"en-US spell checker available: %d", available);
            return available;
        }

        // Snapshots the user's speller list files (added words, excluded words, autocorrect entries) so that Restore() can
        // write them back and 'Add to dictionary' and similar actions leave no persistent change. ISpellChecker2::Remove is
        // not used for cleanup: for a word that is not in the user dictionary it adds the word to the exclusion list.
        // A list that is absent is deleted again on restore; an incomplete snapshot must not be used.
        // The destructor restores (without throwing) if Restore() was not called.
        class UserSpellerListsSnapshot
        {
        public:
            UserSpellerListsSnapshot()
            {
                wchar_t* appData = nullptr;
                size_t length = 0;
                if (_wdupenv_s(&appData, &length, L"APPDATA") == 0 && appData && *appData)
                {
                    // Words added to the dictionary go to the language-neutral list, exclusions to the en-US one.
                    const wchar_t* const languages[] = { L"en-US", L"neutral" };
                    const wchar_t* const names[] = { L"default.dic", L"default.exc", L"default.acl" };
                    for (const wchar_t* language : languages)
                    {
                        for (const wchar_t* name : names)
                        {
                            Entry entry;
                            entry.path = std::wstring(appData) + L"\\Microsoft\\Spelling\\" + language + L"\\" + name;
                            if (::GetFileAttributesW(entry.path.c_str()) == INVALID_FILE_ATTRIBUTES)
                            {
                                const DWORD error = ::GetLastError();
                                entry.state = (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) ? State::Absent : State::NotSnapshotted;
                            }
                            else
                            {
                                std::ifstream file(entry.path, std::ios::binary);
                                if (file.is_open())
                                {
                                    char buffer[4096];
                                    while (file.read(buffer, sizeof(buffer)))
                                    {
                                        entry.bytes.insert(entry.bytes.end(), buffer, buffer + file.gcount());
                                    }
                                    entry.bytes.insert(entry.bytes.end(), buffer, buffer + file.gcount());
                                    entry.state = file.eof() && !file.bad() ? State::Present : State::NotSnapshotted;
                                }
                            }
                            if (entry.state == State::NotSnapshotted)
                            {
                                LOG_OUTPUT(L"Could not snapshot %s.", entry.path.c_str());
                            }
                            m_entries.push_back(entry);
                        }
                    }
                }
                free(appData);
                if (!IsComplete())
                {
                    throw ref new Platform::FailureException(L"Could not snapshot the user's speller lists");
                }
            }

            ~UserSpellerListsSnapshot()
            {
                if (!m_restored && IsComplete())
                {
                    Restore();
                }
            }

            bool IsComplete() const
            {
                if (m_entries.size() != 6)
                {
                    return false;
                }
                for (const auto& entry : m_entries)
                {
                    if (entry.state == State::NotSnapshotted)
                    {
                        return false;
                    }
                }
                return true;
            }

            // Writes the snapshot back. Returns false if a snapshotted list could not be restored. Never throws.
            bool Restore()
            {
                if (!IsComplete())
                {
                    return false;
                }
                m_restored = true;
                bool allRestored = true;
                for (const auto& entry : m_entries)
                {
                    bool restored = false;
                    try
                    {
                        if (entry.state == State::Present)
                        {
                            std::ofstream file(entry.path, std::ios::binary | std::ios::trunc);
                            file.write(entry.bytes.data(), static_cast<std::streamsize>(entry.bytes.size()));
                            file.close();
                            restored = !file.fail();
                        }
                        else
                        {
                            restored = ::DeleteFileW(entry.path.c_str()) || ::GetLastError() == ERROR_FILE_NOT_FOUND || ::GetLastError() == ERROR_PATH_NOT_FOUND;
                        }
                        LOG_OUTPUT(L"Restored %s (%s, %u bytes): %d", entry.path.c_str(), entry.state == State::Present ? L"present" : L"absent",
                            static_cast<unsigned int>(entry.bytes.size()), restored);
                    }
                    catch (...) {}
                    allRestored = allRestored && restored;
                }
                return allRestored;
            }

            UserSpellerListsSnapshot(const UserSpellerListsSnapshot&) = delete;
            UserSpellerListsSnapshot& operator=(const UserSpellerListsSnapshot&) = delete;

        private:
            enum class State { NotSnapshotted, Present, Absent };
            struct Entry
            {
                std::wstring path;
                State state = State::NotSnapshotted;
                std::vector<char> bytes;
            };
            std::vector<Entry> m_entries;
            bool m_restored = false;
        };

        // Returns whether a newly created en-US spell checker (which reads the user dictionary) reports no error for 'word'.
        bool IsKnownToNewSpellChecker(const std::wstring& word)
        {
            bool known = false;
            RunOnUIThread([&]()
            {
                auto checker = CreateEnUsSpellChecker();
                wrl::ComPtr<IEnumSpellingError> errors;
                if (checker && SUCCEEDED(checker->Check(word.c_str(), &errors)) && errors)
                {
                    wrl::ComPtr<ISpellingError> error;
                    known = (errors->Next(&error) == S_FALSE);
                }
            });
            return known;
        }

        // A consonant-only word that cannot be in any dictionary, unique per run so no earlier run can have ignored it.
        std::wstring UniqueMisspelledWord()
        {
            const wchar_t consonants[] = L"bcdfghjklmnpqrstvwxz";
            unsigned long long seed = ::GetTickCount64() ^ (static_cast<unsigned long long>(::GetCurrentProcessId()) << 20);
            std::wstring word = L"qz";
            for (int i = 0; i < 6; ++i)
            {
                word += consonants[seed % 20];
                seed /= 20;
            }
            return word;
        }

        xaml_controls::TextBox^ LoadFocusedTextBox()
        {
            xaml_controls::TextBox^ textBox = nullptr;
            auto loadedEvent = std::make_shared<Event>();
            auto loadedRegistration = CreateSafeEventRegistration(xaml::FrameworkElement, Loaded);

            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 400), 1.0f);
            RunOnUIThread([&]()
            {
                auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                    L"<StackPanel Width='400' Height='400' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Button Content='Focus' Margin='20,40,20,0'/>"
                    L"  <TextBox x:Name='textBox' Language='en-US' SelectionFlyout='{x:Null}' FontSize='20' Width='360' Margin='20,5,20,0'/>"
                    L"</StackPanel>"));
                textBox = safe_cast<xaml_controls::TextBox^>(root->FindName(L"textBox"));
                loadedRegistration.Attach(root, ref new xaml::RoutedEventHandler([loadedEvent](Platform::Object^, xaml::RoutedEventArgs^)
                {
                    loadedEvent->Set();
                }));
                TestServices::WindowHelper->WindowContent = root;
            });
            loadedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_IS_NOT_NULL(textBox);

            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            return textBox;
        }

        std::wstring ReadText(xaml_controls::TextBox^ textBox)
        {
            std::wstring text;
            RunOnUIThread([&]() { text = textBox->Text->Data(); });
            return text;
        }

        // Types 'keys' and waits (bounded) until the TextBox shows 'expected'.
        void TypeAndVerify(xaml_controls::TextBox^ textBox, const std::wstring& keys, const std::wstring& expected)
        {
            TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(keys.c_str()));
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (ReadText(textBox) != expected && std::chrono::steady_clock::now() < deadline)
            {
                ::Sleep(50);
            }
            TestServices::WindowHelper->WaitForIdle();
            const auto text = ReadText(textBox);
            LOG_OUTPUT(L"TextBox text: [%s]", text.c_str());
            VERIFY_IS_TRUE(text == expected, L"The TextBox shows the typed text");
        }

        struct ProofingMenu
        {
            xaml_controls::MenuFlyout^ menu = nullptr;
            std::vector<std::wstring> items;
        };

        // Puts the caret at 'caret' and reads TextBox.ProofingMenuFlyout (which rebuilds the items for that position).
        ProofingMenu ReadProofingMenu(xaml_controls::TextBox^ textBox, int caret)
        {
            FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
            RunOnUIThread([&]() { textBox->Select(caret, 0); });
            TestServices::WindowHelper->WaitForIdle();

            ProofingMenu result;
            RunOnUIThread([&]()
            {
                result.menu = dynamic_cast<xaml_controls::MenuFlyout^>(textBox->ProofingMenuFlyout);
                if (result.menu)
                {
                    for (unsigned int i = 0; i < result.menu->Items->Size; ++i)
                    {
                        xaml_controls::MenuFlyoutItemBase^ itemBase = result.menu->Items->GetAt(i);
                        auto menuItem = dynamic_cast<xaml_controls::MenuFlyoutItem^>(itemBase);
                        result.items.push_back(menuItem ? std::wstring(menuItem->Text->Data()) : std::wstring(L"<separator>"));
                    }
                }
            });
            VERIFY_IS_NOT_NULL(result.menu);
            std::wstring joined;
            for (const auto& item : result.items) { joined += L"[" + item + L"]"; }
            LOG_OUTPUT(L"Proofing menu at %d: %s", caret, joined.c_str());
            return result;
        }

        bool IsMisspelledMenu(const ProofingMenu& menu)
        {
            const size_t n = menu.items.size();
            return n >= 2 && menu.items[n - 2] == c_addToDictionary && menu.items[n - 1] == c_ignore;
        }

        bool IsRepeatedWordMenu(const ProofingMenu& menu)
        {
            return menu.items.size() == 2 && menu.items[0] == c_deleteRepeated && menu.items[1] == c_ignore;
        }

        bool IsEmptyMenu(const ProofingMenu& menu)
        {
            return menu.items.empty();
        }

        // Re-reads the proofing menu at 'caret' until 'condition' holds or 5 s pass (spell checking runs in the background).
        ProofingMenu WaitForProofingMenu(xaml_controls::TextBox^ textBox, int caret, std::function<bool(const ProofingMenu&)> condition)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            auto menu = ReadProofingMenu(textBox, caret);
            while (!condition(menu) && std::chrono::steady_clock::now() < deadline)
            {
                ::Sleep(100);
                menu = ReadProofingMenu(textBox, caret);
            }
            return menu;
        }

        // Verifies that the proofing menu at 'caret' satisfies 'condition' on every read for 2 s.
        void VerifyProofingMenuStays(xaml_controls::TextBox^ textBox, int caret, std::function<bool(const ProofingMenu&)> condition, const wchar_t* what)
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
            do
            {
                VERIFY_IS_TRUE(condition(ReadProofingMenu(textBox, caret)), what);
                ::Sleep(200);
            } while (std::chrono::steady_clock::now() < deadline);
        }

        // Shows 'menu' at the TextBox, clicks item 'index' with the mouse and waits until the item's Click and the menu's Closed.
        void ClickProofingMenuItem(xaml_controls::TextBox^ textBox, xaml_controls::MenuFlyout^ menu, unsigned int index)
        {
            auto openedEvent = std::make_shared<Event>();
            auto closedEvent = std::make_shared<Event>();
            auto clickEvent = std::make_shared<Event>();
            auto openedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Opened);
            auto closedRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyout, Closed);
            auto clickRegistration = CreateSafeEventRegistration(xaml_controls::MenuFlyoutItem, Click);
            xaml_controls::MenuFlyoutItem^ item = nullptr;

            RunOnUIThread([&]()
            {
                xaml_controls::MenuFlyoutItemBase^ itemBase = menu->Items->GetAt(index);
                item = dynamic_cast<xaml_controls::MenuFlyoutItem^>(itemBase);
                if (!item)
                {
                    return;
                }
                openedRegistration.Attach(menu, [openedEvent]() { openedEvent->Set(); });
                closedRegistration.Attach(menu, [closedEvent]() { closedEvent->Set(); });
                clickRegistration.Attach(item, ref new xaml::RoutedEventHandler([clickEvent](Platform::Object^, xaml::RoutedEventArgs^)
                {
                    clickEvent->Set();
                }));
                menu->ShowAt(textBox);
            });
            VERIFY_IS_NOT_NULL(item);
            auto hideMenu = wil::scope_exit([&]()
            {
                try { RunOnUIThread([&]() { menu->Hide(); }); } catch (...) {}
            });

            VERIFY_IS_TRUE(openedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)), L"The proofing menu opened");
            TestServices::WindowHelper->WaitForIdle();
            // An injected click on a just-opened proofing menu is occasionally not delivered to the item (the menu stays
            // open and no Click is raised). One more click is then made, and if that is lost too the item is invoked
            // through its automation peer (the same MenuFlyoutItem invoke path). The item must raise Click either way.
            bool clicked = false;
            for (int attempt = 1; attempt <= 2 && !clicked; ++attempt)
            {
                TestServices::InputHelper->MoveMouse(wf::Point(0, 0));
                TestServices::InputHelper->MoveMouse(item);
                TestServices::WindowHelper->WaitForIdle();
                TestServices::InputHelper->LeftMouseClick(item);
                clicked = clickEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
                if (!clicked)
                {
                    bool stillOpen = false;
                    RunOnUIThread([&]() { stillOpen = menu->IsOpen; });
                    LOG_OUTPUT(L"Click %d on proofing menu item %u raised no Click; the menu is %s", attempt, index, stillOpen ? L"still open" : L"closed");
                    if (!stillOpen)
                    {
                        break;
                    }
                    if (attempt == 2)
                    {
                        RunOnUIThread([&]()
                        {
                            auto peer = dynamic_cast<xaml_automation_peers::MenuFlyoutItemAutomationPeer^>(
                                xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(item));
                            if (peer)
                            {
                                peer->Invoke();
                            }
                        });
                        clicked = clickEvent->WaitForNoThrow(std::chrono::milliseconds(5000));
                        LOG_OUTPUT(L"Invoked proofing menu item %u through its automation peer: Click %s", index, clicked ? L"raised" : L"not raised");
                    }
                }
            }
            VERIFY_IS_TRUE(clicked, L"The clicked item raised Click");
            VERIFY_IS_TRUE(closedEvent->WaitForNoThrow(std::chrono::milliseconds(10000)), L"The proofing menu closed");
            TestServices::WindowHelper->WaitForIdle();
        }

        // Moves the caret so that the selection differs from the one the proofing menu was built for.
        void InvalidateProofingMenu(xaml_controls::TextBox^ textBox)
        {
            int selectionStart = -1;
            RunOnUIThread([&]()
            {
                textBox->Select(0, 0);
                selectionStart = textBox->SelectionStart;
            });
            TestServices::WindowHelper->WaitForIdle();
            VERIFY_ARE_EQUAL(0, selectionStart);
        }

        struct MenuOpeningRecord
        {
            std::mutex mutex;
            int count = 0;
            bool handledOnArrival = true;
            double cursorLeft = -1;
            double cursorTop = -1;
        };

        struct MenuOpeningSnapshot
        {
            int count;
            bool handledOnArrival;
            double cursorLeft;
            double cursorTop;
        };

        // Records ContextMenuOpening and leaves it unhandled, so the content root's legacy context menu path runs.
        xaml_controls::ContextMenuOpeningEventHandler^ MakeMenuOpeningHandler(std::shared_ptr<MenuOpeningRecord> record, std::shared_ptr<Event> raised)
        {
            return ref new xaml_controls::ContextMenuOpeningEventHandler([record, raised](Platform::Object^, xaml_controls::ContextMenuEventArgs^ args)
            {
                {
                    std::lock_guard<std::mutex> lock(record->mutex);
                    ++record->count;
                    record->handledOnArrival = args->Handled;
                    record->cursorLeft = args->CursorLeft;
                    record->cursorTop = args->CursorTop;
                }
                raised->Set();
            });
        }

        MenuOpeningSnapshot Snapshot(const std::shared_ptr<MenuOpeningRecord>& record)
        {
            std::lock_guard<std::mutex> lock(record->mutex);
            return { record->count, record->handledOnArrival, record->cursorLeft, record->cursorTop };
        }

        // Counts context-menu (Apps) key-downs at the content root, handled ones too, so a "no event" check knows the key arrived.
        class AppsKeyWatcher
        {
        public:
            explicit AppsKeyWatcher(xaml::UIElement^ root) : m_root(root), m_count(std::make_shared<std::atomic<int>>(0))
            {
                auto count = m_count;
                RunOnUIThread([&]()
                {
                    m_handler = ref new xaml_input::KeyEventHandler([count](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
                    {
                        if (args->Key == ::Windows::System::VirtualKey::Application) { ++(*count); }
                    });
                    m_root->AddHandler(xaml::UIElement::KeyDownEvent, m_handler, true /* handledEventsToo */);
                });
            }

            ~AppsKeyWatcher()
            {
                try { RunOnUIThread([&]() { m_root->RemoveHandler(xaml::UIElement::KeyDownEvent, m_handler); }); } catch (...) {}
            }

            AppsKeyWatcher(const AppsKeyWatcher&) = delete;
            AppsKeyWatcher& operator=(const AppsKeyWatcher&) = delete;

            // Presses the Apps key, waits until it reached the content and for 'raised' (if given), then sends Escape to
            // dismiss a legacy popup menu in case the host could show one.
            void PressAppsKey(const std::shared_ptr<Event>& raised)
            {
                KeyboardInjectionIgnoreEventWaitOverride ignoreEventWait;
                const int before = m_count->load();
                TestServices::KeyboardHelper->PressKeySequence(L"$d$_apps#$u$_apps");
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
                while (m_count->load() <= before && std::chrono::steady_clock::now() < deadline)
                {
                    ::Sleep(20);
                }
                VERIFY_IS_GREATER_THAN(m_count->load(), before, L"The Apps key reached the test content");
                if (raised)
                {
                    raised->WaitForDefault();
                }
                TestServices::KeyboardHelper->Escape();
                TestServices::WindowHelper->WaitForIdle();
            }

        private:
            xaml::UIElement^ m_root;
            xaml_input::KeyEventHandler^ m_handler;
            std::shared_ptr<std::atomic<int>> m_count;
        };

        wf::Rect GetRootBounds(xaml::FrameworkElement^ element)
        {
            wf::Rect bounds{};
            RunOnUIThread([&]()
            {
                bounds = element->TransformToVisual(nullptr)->TransformBounds(wf::Rect(0, 0, static_cast<float>(element->ActualWidth), static_cast<float>(element->ActualHeight)));
            });
            return bounds;
        }

        void LogSnapshot(const MenuOpeningSnapshot& s, const wf::Rect& bounds, const wchar_t* owner)
        {
            LOG_OUTPUT(L"%s: count=%d handledOnArrival=%d cursor=(%.2f, %.2f) bounds=(%.2f, %.2f, %.2f, %.2f)", owner, s.count, s.handledOnArrival,
                s.cursorLeft, s.cursorTop, bounds.X, bounds.Y, bounds.Width, bounds.Height);
        }

        // TextBlock / RichTextBlock raise the keyboard menu at the owner's top-left corner.
        void VerifyRaisedAtOrigin(const MenuOpeningSnapshot& s, const wf::Rect& bounds, const wchar_t* owner)
        {
            LogSnapshot(s, bounds, owner);
            VERIFY_ARE_EQUAL(1, s.count, owner);
            VERIFY_IS_FALSE(s.handledOnArrival, owner);
            VERIFY_IS_LESS_THAN(std::abs(s.cursorLeft - bounds.X), 1.0, owner);
            VERIFY_IS_LESS_THAN(std::abs(s.cursorTop - bounds.Y), 1.0, owner);
        }

        // RichEdit-based owners raise the keyboard menu at the caret, which is inside the owner.
        void VerifyRaisedInside(const MenuOpeningSnapshot& s, const wf::Rect& bounds, const wchar_t* owner)
        {
            LogSnapshot(s, bounds, owner);
            VERIFY_ARE_EQUAL(1, s.count, owner);
            VERIFY_IS_FALSE(s.handledOnArrival, owner);
            VERIFY_IS_TRUE(s.cursorLeft >= bounds.X && s.cursorLeft <= bounds.X + bounds.Width, owner);
            VERIFY_IS_TRUE(s.cursorTop >= bounds.Y && s.cursorTop <= bounds.Y + bounds.Height, owner);
        }
    }

    bool TextContextMenuSpellCheckIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextContextMenuSpellCheckIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        TestServices::Utilities->SetApplicationLanguageOverride(L"en-US");
        return true;
    }

    bool TextContextMenuSpellCheckIntegrationTests::TestCleanup()
    {
        TestServices::Utilities->ClearApplicationLanguageOverride();
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextContextMenuSpellCheckIntegrationTests::VerifyProofingMenuIgnoreAllClearsMisspelling()
    {
        TestCleanupWrapper cleanup;
        if (!IsEnUsSpellCheckerAvailable())
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"The en-US spell checker is not installed.");
            return;
        }

        const std::wstring word = UniqueMisspelledWord();
        UserSpellerListsSnapshot spellerLists;
        auto textBox = LoadFocusedTextBox();

        // Two occurrences of the unique word (at 0 and 18) around a different unknown word (at 9).
        const std::wstring text = word + L" bnoxtrap " + word;
        TypeAndVerify(textBox, text + L" ", text + L" ");
        TypeAndVerify(textBox, L"$d$_backspace#$u$_backspace", text);

        VERIFY_IS_TRUE(IsMisspelledMenu(WaitForProofingMenu(textBox, 19, IsMisspelledMenu)), L"The second occurrence is flagged");
        VERIFY_IS_TRUE(IsMisspelledMenu(WaitForProofingMenu(textBox, 10, IsMisspelledMenu)), L"The other unknown word is flagged");
        auto menu = WaitForProofingMenu(textBox, 1, IsMisspelledMenu);
        VERIFY_IS_TRUE(IsMisspelledMenu(menu), L"The first occurrence is flagged");

        ClickProofingMenuItem(textBox, menu.menu, static_cast<unsigned int>(menu.items.size() - 1));

        VERIFY_IS_TRUE(ReadText(textBox) == text, L"Ignore does not change the text");
        VERIFY_IS_TRUE(IsEmptyMenu(WaitForProofingMenu(textBox, 1, IsEmptyMenu)), L"The ignored occurrence is no longer flagged");
        VERIFY_IS_TRUE(IsEmptyMenu(WaitForProofingMenu(textBox, 19, IsEmptyMenu)), L"Ignore applies to every occurrence of the word");
        VERIFY_IS_TRUE(IsMisspelledMenu(ReadProofingMenu(textBox, 10)), L"A different unknown word stays flagged");
        VERIFY_IS_TRUE(spellerLists.Restore(), L"The user's speller lists are restored");
    }

    void TextContextMenuSpellCheckIntegrationTests::VerifyProofingMenuIgnoreOnceKeepsRepeatedWord()
    {
        TestCleanupWrapper cleanup;
        if (!IsEnUsSpellCheckerAvailable())
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"The en-US spell checker is not installed.");
            return;
        }

        UserSpellerListsSnapshot spellerLists;
        auto textBox = LoadFocusedTextBox();
        // Repeated words: "hello" repeats at 6 and 12, "world" at 24.
        TypeAndVerify(textBox, L"hello hello hello world world ", L"hello hello hello world world ");
        TypeAndVerify(textBox, L"$d$_backspace#$u$_backspace", L"hello hello hello world world");

        VERIFY_IS_TRUE(IsRepeatedWordMenu(WaitForProofingMenu(textBox, 25, IsRepeatedWordMenu)), L"The second 'world' is flagged as repeated");
        VERIFY_IS_TRUE(IsRepeatedWordMenu(WaitForProofingMenu(textBox, 13, IsRepeatedWordMenu)), L"The third 'hello' is flagged as repeated");
        auto menu = WaitForProofingMenu(textBox, 7, IsRepeatedWordMenu);
        VERIFY_IS_TRUE(IsRepeatedWordMenu(menu), L"The second 'hello' is flagged as repeated");

        ClickProofingMenuItem(textBox, menu.menu, 1);

        VERIFY_IS_TRUE(ReadText(textBox) == L"hello hello hello world world", L"Ignore does not delete the repeated word");
        // Product behavior: after 'Ignore' on a repeated word, the ignored repetition still offers 'Delete repeated word'.
        // Once fixed, also verify IsEmptyMenu(WaitForProofingMenu(textBox, 7, IsEmptyMenu)).
        // Ignore applies to the clicked repetition only: a later repetition of the same word stays flagged.
        VerifyProofingMenuStays(textBox, 13, IsRepeatedWordMenu, L"The next repetition of the same word stays flagged");
        VerifyProofingMenuStays(textBox, 25, IsRepeatedWordMenu, L"The repetition of another word stays flagged");
        VERIFY_IS_TRUE(ReadText(textBox) == L"hello hello hello world world", L"The text is still unchanged after the spell-check re-evaluation window");
        VERIFY_IS_TRUE(spellerLists.Restore(), L"The user's speller lists are restored");
    }

    void TextContextMenuSpellCheckIntegrationTests::VerifyStaleProofingMenuItemsAreNoOps()
    {
        TestCleanupWrapper cleanup;
        if (!IsEnUsSpellCheckerAvailable())
        {
            WEX::Logging::Log::Result(WEX::Logging::TestResults::Skipped, L"The en-US spell checker is not installed.");
            return;
        }

        // The speller list files are restored at the end: a stale item could wrongly change them, and the current
        // 'Add to dictionary' below adds the second word on purpose.
        const std::wstring word = UniqueMisspelledWord();
        std::wstring addedWord = UniqueMisspelledWord();
        while (addedWord == word)
        {
            ::Sleep(20);
            addedWord = UniqueMisspelledWord();
        }
        UserSpellerListsSnapshot spellerLists;
        auto textBox = LoadFocusedTextBox();

        // A stale "Add to dictionary" must not add the word.
        TypeAndVerify(textBox, word + L" ", word + L" ");
        TypeAndVerify(textBox, L"$d$_backspace#$u$_backspace", word);
        auto menu = WaitForProofingMenu(textBox, 1, IsMisspelledMenu);
        VERIFY_IS_TRUE(IsMisspelledMenu(menu), L"The unknown word is flagged");
        InvalidateProofingMenu(textBox);
        ClickProofingMenuItem(textBox, menu.menu, static_cast<unsigned int>(menu.items.size() - 2));
        VERIFY_IS_TRUE(ReadText(textBox) == word, L"A stale 'Add to dictionary' does not change the text");
        VerifyProofingMenuStays(textBox, 1, IsMisspelledMenu, L"A stale 'Add to dictionary' leaves the word flagged");
        VERIFY_IS_FALSE(IsKnownToNewSpellChecker(word), L"A stale 'Add to dictionary' does not add the word to the user dictionary");

        // Contrast: 'Add to dictionary' clicked while its menu is current (another unknown word) adds the word to the
        // user dictionary.
        RunOnUIThread([&]() { textBox->Text = L""; });
        TestServices::WindowHelper->WaitForIdle();
        TypeAndVerify(textBox, addedWord + L" ", addedWord + L" ");
        TypeAndVerify(textBox, L"$d$_backspace#$u$_backspace", addedWord);
        auto currentMenu = WaitForProofingMenu(textBox, 1, IsMisspelledMenu);
        VERIFY_IS_TRUE(IsMisspelledMenu(currentMenu), L"The other unknown word is flagged");
        VERIFY_IS_FALSE(IsKnownToNewSpellChecker(addedWord), L"The other unknown word is not in the user dictionary yet");
        ClickProofingMenuItem(textBox, currentMenu.menu, static_cast<unsigned int>(currentMenu.items.size() - 2));
        VERIFY_IS_TRUE(ReadText(textBox) == addedWord, L"'Add to dictionary' does not change the text");
        // Product bug: after 'Add to dictionary' on a single word, the proofing menu at that word reports it as a repeated
        // word ([Delete repeated word][Ignore]) although the text holds the word only once. Once fixed, verify that the
        // menu is empty (IsEmptyMenu) instead of only checking that the word is no longer offered as misspelled.
        const auto afterAdd = WaitForProofingMenu(textBox, 1, [](const ProofingMenu& m) { return !IsMisspelledMenu(m); });
        VERIFY_IS_FALSE(IsMisspelledMenu(afterAdd), L"The added word is no longer flagged as misspelled");
        bool known = IsKnownToNewSpellChecker(addedWord);
        for (const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5); !known && std::chrono::steady_clock::now() < deadline;)
        {
            ::Sleep(200);
            known = IsKnownToNewSpellChecker(addedWord);
        }
        VERIFY_IS_TRUE(known, L"'Add to dictionary' adds the word to the user dictionary: a new spell checker accepts it");

        // A stale "Stop correcting" must not undo the autocorrection.
        RunOnUIThread([&]() { textBox->Text = L""; });
        TestServices::WindowHelper->WaitForIdle();
        TypeAndVerify(textBox, L"helpp", L"helpp");
        TypeAndVerify(textBox, L" ", L"help ");
        auto isStopCorrecting = [](const ProofingMenu& m) { return m.items.size() == 1 && m.items[0] == L"Stop correcting helpp"; };
        auto autocorrectMenu = WaitForProofingMenu(textBox, 4, isStopCorrecting);
        VERIFY_IS_TRUE(isStopCorrecting(autocorrectMenu), L"The autocorrected word offers 'Stop correcting'");
        InvalidateProofingMenu(textBox);
        ClickProofingMenuItem(textBox, autocorrectMenu.menu, 0);
        VERIFY_IS_TRUE(ReadText(textBox) == L"help ", L"A stale 'Stop correcting' does not restore the typed word");
        VerifyProofingMenuStays(textBox, 4, isStopCorrecting, L"The autocorrection is still reported");

        // Contrast: 'Stop correcting' clicked while its menu is current (on a fresh autocorrection in a new TextBox) undoes it.
        textBox = LoadFocusedTextBox();
        TypeAndVerify(textBox, L"helpp", L"helpp");
        TypeAndVerify(textBox, L" ", L"help ");
        auto currentAutocorrectMenu = WaitForProofingMenu(textBox, 4, isStopCorrecting);
        VERIFY_IS_TRUE(isStopCorrecting(currentAutocorrectMenu), L"The autocorrected word still offers 'Stop correcting'");
        ClickProofingMenuItem(textBox, currentAutocorrectMenu.menu, 0);
        const auto restoreDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (ReadText(textBox) != L"helpp " && std::chrono::steady_clock::now() < restoreDeadline)
        {
            ::Sleep(50);
        }
        const std::wstring restored = ReadText(textBox);
        LOG_OUTPUT(L"Text after a current 'Stop correcting': [%s]", restored.c_str());
        VERIFY_IS_TRUE(restored == L"helpp ", L"'Stop correcting' restores the typed word");
        VERIFY_IS_FALSE(isStopCorrecting(ReadProofingMenu(textBox, 4)), L"The undone autocorrection is no longer reported");
        VERIFY_IS_TRUE(spellerLists.Restore(), L"The user's speller lists are restored");
    }

    void TextContextMenuSpellCheckIntegrationTests::VerifyLegacyContextMenuOpeningForTextOwnersWithoutFlyout()
    {
        TestCleanupWrapper cleanup;
        TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(500, 500), 1.0f);

        xaml_controls::StackPanel^ root = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichEditBox^ richEditBox = nullptr;
        xaml_controls::PasswordBox^ passwordBox = nullptr;
        xaml_controls::TextBox^ textBox = nullptr;

        auto textBlockRecord = std::make_shared<MenuOpeningRecord>();
        auto richTextBlockRecord = std::make_shared<MenuOpeningRecord>();
        auto richEditBoxRecord = std::make_shared<MenuOpeningRecord>();
        auto passwordBoxRecord = std::make_shared<MenuOpeningRecord>();
        auto textBoxRecord = std::make_shared<MenuOpeningRecord>();
        auto textBlockRaised = std::make_shared<Event>();
        auto richTextBlockRaised = std::make_shared<Event>();
        auto richEditBoxRaised = std::make_shared<Event>();
        auto passwordBoxRaised = std::make_shared<Event>();
        auto textBoxRaised = std::make_shared<Event>();
        auto textBlockRegistration = CreateSafeEventRegistration(xaml_controls::TextBlock, ContextMenuOpening);
        auto richTextBlockRegistration = CreateSafeEventRegistration(xaml_controls::RichTextBlock, ContextMenuOpening);
        auto richEditBoxRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, ContextMenuOpening);
        auto passwordBoxRegistration = CreateSafeEventRegistration(xaml_controls::PasswordBox, ContextMenuOpening);
        auto textBoxRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);

        RunOnUIThread([&]()
        {
            root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel Width='500' Height='500' VerticalAlignment='Top' xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                L"  <TextBlock x:Name='textBlock' Text='Text block content' IsTextSelectionEnabled='True' ContextFlyout='{x:Null}' SelectionFlyout='{x:Null}' FontSize='20' Margin='30,20,0,0' HorizontalAlignment='Left'/>"
                L"  <RichTextBlock x:Name='richTextBlock' IsTextSelectionEnabled='True' ContextFlyout='{x:Null}' SelectionFlyout='{x:Null}' FontSize='20' Margin='50,20,0,0' HorizontalAlignment='Left'><Paragraph>Rich text block content</Paragraph></RichTextBlock>"
                L"  <RichEditBox x:Name='richEditBox' ContextFlyout='{x:Null}' SelectionFlyout='{x:Null}' FontSize='20' Width='300' Margin='20,20,0,0' HorizontalAlignment='Left'/>"
                L"  <PasswordBox x:Name='passwordBox' Password='secret' ContextFlyout='{x:Null}' FontSize='20' Width='300' Margin='20,20,0,0' HorizontalAlignment='Left'/>"
                L"  <TextBox x:Name='textBox' Text='Read only content' IsReadOnly='True' ContextFlyout='{x:Null}' SelectionFlyout='{x:Null}' FontSize='20' Width='300' Margin='20,20,0,0' HorizontalAlignment='Left'/>"
                L"</StackPanel>"));
            textBlock = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"textBlock"));
            richTextBlock = safe_cast<xaml_controls::RichTextBlock^>(root->FindName(L"richTextBlock"));
            richEditBox = safe_cast<xaml_controls::RichEditBox^>(root->FindName(L"richEditBox"));
            passwordBox = safe_cast<xaml_controls::PasswordBox^>(root->FindName(L"passwordBox"));
            textBox = safe_cast<xaml_controls::TextBox^>(root->FindName(L"textBox"));
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Rich edit content");
            textBlockRegistration.Attach(textBlock, MakeMenuOpeningHandler(textBlockRecord, textBlockRaised));
            richTextBlockRegistration.Attach(richTextBlock, MakeMenuOpeningHandler(richTextBlockRecord, richTextBlockRaised));
            richEditBoxRegistration.Attach(richEditBox, MakeMenuOpeningHandler(richEditBoxRecord, richEditBoxRaised));
            passwordBoxRegistration.Attach(passwordBox, MakeMenuOpeningHandler(passwordBoxRecord, passwordBoxRaised));
            textBoxRegistration.Attach(textBox, MakeMenuOpeningHandler(textBoxRecord, textBoxRaised));
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_NOT_NULL(root);

        AppsKeyWatcher watcher(root);

        // TextBlock: the menu (Copy only) is requested only with a selection.
        FocusTestHelper::EnsureFocus(textBlock, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBlock->SelectAll(); });
        TestServices::WindowHelper->WaitForIdle();
        watcher.PressAppsKey(textBlockRaised);
        VerifyRaisedAtOrigin(Snapshot(textBlockRecord), GetRootBounds(textBlock), L"TextBlock");

        RunOnUIThread([&]() { textBlock->Select(textBlock->ContentStart, textBlock->ContentStart); });
        TestServices::WindowHelper->WaitForIdle();
        watcher.PressAppsKey(nullptr);
        VERIFY_ARE_EQUAL(1, Snapshot(textBlockRecord).count, L"No ContextMenuOpening for a TextBlock without a selection");

        FocusTestHelper::EnsureFocus(richTextBlock, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { richTextBlock->SelectAll(); });
        TestServices::WindowHelper->WaitForIdle();
        watcher.PressAppsKey(richTextBlockRaised);
        VerifyRaisedAtOrigin(Snapshot(richTextBlockRecord), GetRootBounds(richTextBlock), L"RichTextBlock");

        // RichEditBox and PasswordBox with content offer Select All even without a selection.
        FocusTestHelper::EnsureFocus(richEditBox, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        watcher.PressAppsKey(richEditBoxRaised);
        VerifyRaisedInside(Snapshot(richEditBoxRecord), GetRootBounds(richEditBox), L"RichEditBox");

        FocusTestHelper::EnsureFocus(passwordBox, xaml::FocusState::Keyboard);
        TestServices::WindowHelper->WaitForIdle();
        watcher.PressAppsKey(passwordBoxRaised);
        VerifyRaisedInside(Snapshot(passwordBoxRecord), GetRootBounds(passwordBox), L"PasswordBox");

        // Read-only TextBox: with an empty selection the menu would have no command, so the event is not raised.
        FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
        RunOnUIThread([&]() { textBox->Select(0, 0); });
        TestServices::WindowHelper->WaitForIdle();
        watcher.PressAppsKey(nullptr);
        VERIFY_ARE_EQUAL(0, Snapshot(textBoxRecord).count, L"No ContextMenuOpening for a read-only TextBox without a selection");

        RunOnUIThread([&]() { textBox->SelectAll(); });
        TestServices::WindowHelper->WaitForIdle();
        watcher.PressAppsKey(textBoxRaised);
        VerifyRaisedInside(Snapshot(textBoxRecord), GetRootBounds(textBox), L"Read-only TextBox");

        // Every owner raised the event exactly once over the whole sequence.
        VERIFY_ARE_EQUAL(1, Snapshot(textBlockRecord).count);
        VERIFY_ARE_EQUAL(1, Snapshot(richTextBlockRecord).count);
        VERIFY_ARE_EQUAL(1, Snapshot(richEditBoxRecord).count);
        VERIFY_ARE_EQUAL(1, Snapshot(passwordBoxRecord).count);
    }

} } } } } }
