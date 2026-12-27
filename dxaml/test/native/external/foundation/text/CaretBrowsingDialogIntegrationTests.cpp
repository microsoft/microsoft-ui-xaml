// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CaretBrowsingDialogIntegrationTests.h"
#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>
#include <TreeHelper.h>
#include <FocusTestHelper.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    namespace
    {
        struct CaretScene
        {
            Panel^ root = nullptr;
            Button^ button = nullptr;
            TextBlock^ text = nullptr;
        };

        struct DialogInfo
        {
            ContentDialog^ dialog = nullptr;
            int contentChildren = -1;
            Platform::String^ title = nullptr;
            Platform::String^ primaryText = nullptr;
            Platform::String^ secondaryText = nullptr;
        };

        CaretScene LoadScene(Platform::String^ body)
        {
            CaretScene scene;
            RunOnUIThread([&]()
            {
                scene.root = safe_cast<Panel^>(XamlReader::Load(ref new Platform::String(
                    L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<Button x:Name='button' Content='Button'/>") + body + L"</StackPanel>"));
                scene.button = safe_cast<Button^>(scene.root->FindName(L"button"));
                scene.text = dynamic_cast<TextBlock^>(scene.root->FindName(L"text"));
                TestServices::WindowHelper->WindowContent = scene.root;
            });
            TestServices::WindowHelper->WaitForIdle();
            return scene;
        }

        // An open ContentDialog has two open popups (smoke layer + dialog); only the dialog popup's Child is the dialog.
        std::vector<ContentDialog^> GetOpenDialogs(xaml::XamlRoot^ xamlRoot, unsigned int* popupCount = nullptr)
        {
            std::vector<ContentDialog^> dialogs;
            auto popups = VisualTreeHelper::GetOpenPopupsForXamlRoot(xamlRoot);
            if (popupCount) { *popupCount = popups->Size; }
            for (auto popup : popups)
            {
                if (auto dialog = dynamic_cast<ContentDialog^>(popup->Child))
                {
                    dialogs.push_back(dialog);
                }
            }
            return dialogs;
        }

        bool HasText(Platform::String^ text)
        {
            return text != nullptr && !text->IsEmpty();
        }

        Platform::String^ TextOf(Platform::Object^ value)
        {
            auto textBlock = dynamic_cast<TextBlock^>(value);
            return textBlock ? textBlock->Text : nullptr;
        }

        // Presses F7 (optionally after focusing the scene's Button) and returns the single ContentDialog that is open afterwards.
        DialogInfo PressF7(const CaretScene& scene, bool expectDialog, bool focusButton = true)
        {
            if (focusButton)
            {
                FocusTestHelper::EnsureFocus(scene.button, FocusState::Keyboard);
            }
            TestServices::KeyboardHelper->PressKeySequence(L"$d$_f7#$u$_f7");

            DialogInfo info;
            unsigned int popupCount = 0;
            size_t dialogCount = 0;
            // ShowAsync opens the dialog asynchronously; poll a bounded number of idle passes.
            for (int i = 0; i < (expectDialog ? 20 : 3) && !info.dialog; ++i)
            {
                TestServices::WindowHelper->WaitForIdle();
                RunOnUIThread([&]()
                {
                    auto dialogs = GetOpenDialogs(scene.root->XamlRoot, &popupCount);
                    dialogCount = dialogs.size();
                    if (dialogCount == 1)
                    {
                        info.dialog = dialogs[0];
                        auto content = dynamic_cast<Panel^>(info.dialog->Content);
                        info.contentChildren = content ? static_cast<int>(content->Children->Size) : -1;
                        info.title = TextOf(info.dialog->Title);
                        info.primaryText = info.dialog->PrimaryButtonText;
                        info.secondaryText = info.dialog->SecondaryButtonText;
                    }
                });
            }
            LOG_OUTPUT(L"After F7: %u open popups, %u ContentDialogs", popupCount, static_cast<unsigned int>(dialogCount));
            if (expectDialog)
            {
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(dialogCount));
                VERIFY_IS_NOT_NULL(info.dialog);
            }
            else
            {
                VERIFY_ARE_EQUAL(0u, popupCount);
            }
            TestServices::WindowHelper->WaitForIdle();
            return info;
        }

        void ClickAndWait(FrameworkElement^ element)
        {
            TestServices::InputHelper->LeftMouseClick(element);
            TestServices::WindowHelper->WaitForIdle();
        }

        // Clicks a dialog template button ("PrimaryButton"/"SecondaryButton") and waits for the dialog to close.
        void ClickDialogButtonAndWaitForClose(const CaretScene& scene, ContentDialog^ dialog, Platform::String^ buttonName)
        {
            auto closedEvent = std::make_shared<Event>();
            auto closedRegistration = CreateSafeEventRegistration(ContentDialog, Closed);
            FrameworkElement^ button = nullptr;
            RunOnUIThread([&]()
            {
                closedRegistration.Attach(dialog, ref new wf::TypedEventHandler<ContentDialog^, ContentDialogClosedEventArgs^>(
                    [closedEvent](ContentDialog^, ContentDialogClosedEventArgs^) { closedEvent->Set(); }));
                button = TreeHelper::GetVisualChildByName(dialog, buttonName);
            });
            VERIFY_IS_NOT_NULL(button);
            if (!button)
            {
                return;
            }
            ClickAndWait(button);
            closedEvent->WaitForDefault();
            closedRegistration.Detach();
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(GetOpenDialogs(scene.root->XamlRoot).size()));
            });
        }

        // Clicks the selectable TextBlock and returns whether it shows a caret (its only visual child), i.e. caret browsing is on.
        // The Button is clicked first so the text click is never the second click of a double-click: that selects a word, and a
        // non-empty selection hides the caret whatever the caret-browsing state.
        bool ClickTextShowsCaret(const CaretScene& scene)
        {
            ClickAndWait(scene.button);
            ClickAndWait(scene.text);
            int children = -1;
            int selected = -1;
            RunOnUIThread([&]() { children = VisualTreeHelper::GetChildrenCount(scene.text); selected = static_cast<int>(scene.text->SelectedText->Length()); });
            LOG_OUTPUT(L"TextBlock children after click: %d", children);
            VERIFY_ARE_EQUAL(0, selected);
            VERIFY_IS_TRUE(children == 0 || children == 1);
            return children == 1;
        }

        // A selectable TextBlock (IsTabStop false) is keyboard focusable for UI Automation exactly while caret browsing is on.
        bool TextIsKeyboardFocusable(const CaretScene& scene)
        {
            bool focusable = false;
            RunOnUIThread([&]() { focusable = Automation::Peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.text)->IsKeyboardFocusable(); });
            return focusable;
        }

        // Loads string 'id' the way Microsoft.UI.Xaml.dll loads its localized resources (CXcpBrowserHost::GetLocalizedResourceString):
        // language-neutral string block of the module that implements 'xamlObject' (the OS resource loader resolves it from the
        // module's MUI satellite with the same UI-language fallback) with an en-US fallback. Call on the UI thread.
        Platform::String^ LoadFrameworkString(Platform::Object^ xamlObject, unsigned int id)
        {
            HMODULE module = nullptr;
            auto vtable = *reinterpret_cast<LPCWSTR*>(reinterpret_cast<IInspectable*>(xamlObject));
            if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, vtable, &module))
            {
                return nullptr;
            }
            auto block = MAKEINTRESOURCEW(id / 16 + 1);
            HRSRC info = FindResourceExW(module, RT_STRING, block, MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL));
            if (!info) { info = FindResourceExW(module, RT_STRING, block, MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US)); }
            auto entry = info ? static_cast<const wchar_t*>(LoadResource(module, info)) : nullptr;
            if (!entry) { return nullptr; }
            const wchar_t* end = entry + SizeofResource(module, info) / sizeof(wchar_t);
            // A string block holds 16 length-prefixed strings.
            for (unsigned int i = 0; i < id % 16 && entry < end; ++i) { entry += *entry + 1; }
            if (entry >= end || entry + 1 + *entry > end) { return nullptr; }
            return ref new Platform::String(entry + 1, *entry);
        }

        // TEXT_CARETBROWSING_DIALOG_TURNON_TITLE / TURNOFF_TITLE (dxaml\xcp\inc\localizedResource.h).
        const unsigned int c_turnOnTitleId = 5584;
        const unsigned int c_turnOffTitleId = 5585;

        Panel^ DialogContent(ContentDialog^ dialog)
        {
            return safe_cast<Panel^>(dialog->Content);
        }

        // Resets the process-global caret-browsing state and hides any open ContentDialog (failure paths included).
        auto MakeCaretBrowsingGuard()
        {
            TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
            return wil::scope_exit([]()
            {
                try
                {
                    RunOnUIThread([]()
                    {
                        auto content = TestServices::WindowHelper->WindowContent;
                        if (content && content->XamlRoot)
                        {
                            for (auto dialog : GetOpenDialogs(content->XamlRoot))
                            {
                                dialog->Hide();
                            }
                        }
                    });
                    TestServices::WindowHelper->WaitForIdle();
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Ignoring a failure while hiding ContentDialogs.");
                }
                TestServices::WindowHelper->SetCaretBrowsingModeGlobal(false, false);
            });
        }

        const wchar_t c_selectableText[] = L"<TextBlock x:Name='text' IsTextSelectionEnabled='True' Text='Hello World' FontSize='15'/>";
    }

    bool CaretBrowsingDialogIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CaretBrowsingDialogIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CaretBrowsingDialogIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CaretBrowsingDialogIntegrationTests::VerifyF7TurnOnThenTurnOffDialogTogglesCaretBrowsing()
    {
        TestCleanupWrapper cleanup;
        auto guard = MakeCaretBrowsingGuard();
        auto scene = LoadScene(ref new Platform::String(c_selectableText));

        auto turnOn = PressF7(scene, true);
        if (!turnOn.dialog) { return; }
        // Each dialog shows the framework's own localized title for its state (language independent).
        Platform::String^ turnOnTitle = nullptr;
        Platform::String^ turnOffTitle = nullptr;
        RunOnUIThread([&]()
        {
            turnOnTitle = LoadFrameworkString(turnOn.dialog, c_turnOnTitleId);
            turnOffTitle = LoadFrameworkString(turnOn.dialog, c_turnOffTitleId);
        });
        VERIFY_IS_TRUE(HasText(turnOnTitle) && HasText(turnOffTitle));
        LOG_OUTPUT(L"Framework titles: on='%s' off='%s'; dialog title='%s'", turnOnTitle ? turnOnTitle->Data() : L"", turnOffTitle ? turnOffTitle->Data() : L"", turnOn.title ? turnOn.title->Data() : L"");
        VERIFY_ARE_NOT_EQUAL(turnOnTitle, turnOffTitle);
        VERIFY_ARE_EQUAL(turnOnTitle, turnOn.title);
        VERIFY_ARE_EQUAL(3, turnOn.contentChildren);
        VERIFY_IS_TRUE(HasText(turnOn.title));
        VERIFY_IS_TRUE(HasText(turnOn.primaryText));
        VERIFY_IS_TRUE(HasText(turnOn.secondaryText));
        VERIFY_ARE_NOT_EQUAL(turnOn.primaryText, turnOn.secondaryText);
        RunOnUIThread([&]()
        {
            auto content = DialogContent(turnOn.dialog);
            auto checkBox = dynamic_cast<CheckBox^>(content->FindName(L"notPopAgainCheckBox"));
            VERIFY_IS_NOT_NULL(checkBox);
            if (!checkBox) { return; }
            VERIFY_IS_FALSE(checkBox->IsChecked->Value);
            VERIFY_IS_TRUE(HasText(TextOf(checkBox->Content)));
            VERIFY_IS_TRUE(HasText(TextOf(content->FindName(L"content"))));
        });

        // F7 while the dialog is open (focus is inside it) must not open a second dialog or replace it.
        auto stillOpen = PressF7(scene, true, false /*focusButton*/);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(turnOn.dialog, stillOpen.dialog));

        ClickDialogButtonAndWaitForClose(scene, turnOn.dialog, L"PrimaryButton");
        VERIFY_IS_TRUE(ClickTextShowsCaret(scene));

        auto turnOff = PressF7(scene, true);
        if (!turnOff.dialog) { return; }
        VERIFY_IS_FALSE(ControlHelper::AreSameObject(turnOn.dialog, turnOff.dialog));
        VERIFY_ARE_EQUAL(0, turnOff.contentChildren);
        VERIFY_IS_TRUE(HasText(turnOff.title));
        VERIFY_ARE_NOT_EQUAL(turnOn.title, turnOff.title);
        VERIFY_ARE_EQUAL(turnOffTitle, turnOff.title);
        VERIFY_ARE_EQUAL(turnOn.primaryText, turnOff.primaryText);
        VERIFY_ARE_EQUAL(turnOn.secondaryText, turnOff.secondaryText);

        ClickDialogButtonAndWaitForClose(scene, turnOff.dialog, L"PrimaryButton");
        VERIFY_IS_FALSE(ClickTextShowsCaret(scene));
    }

    void CaretBrowsingDialogIntegrationTests::VerifyF7DialogNoWithDoNotAskAgainDisablesF7()
    {
        TestCleanupWrapper cleanup;
        auto guard = MakeCaretBrowsingGuard();
        auto scene = LoadScene(ref new Platform::String(c_selectableText));

        auto info = PressF7(scene, true);
        if (!info.dialog) { return; }
        CheckBox^ checkBox = nullptr;
        RunOnUIThread([&]() { checkBox = dynamic_cast<CheckBox^>(DialogContent(info.dialog)->FindName(L"notPopAgainCheckBox")); });
        VERIFY_IS_NOT_NULL(checkBox);
        if (!checkBox) { return; }
        ClickAndWait(checkBox);
        RunOnUIThread([&]() { VERIFY_IS_TRUE(checkBox->IsChecked->Value); });

        ClickDialogButtonAndWaitForClose(scene, info.dialog, L"SecondaryButton");
        VERIFY_IS_FALSE(ClickTextShowsCaret(scene));
        VERIFY_IS_FALSE(TextIsKeyboardFocusable(scene));

        // F7 is now disabled: repeated presses show no dialog, keep focus on the Button and never turn caret browsing on.
        for (int press = 1; press <= 2; ++press)
        {
            LOG_OUTPUT(L"F7 press %d after 'No' with 'do not ask again'", press);
            PressF7(scene, false);
            RunOnUIThread([&]()
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(scene.button, FocusManager::GetFocusedElement(scene.root->XamlRoot)));
            });
            VERIFY_IS_FALSE(TextIsKeyboardFocusable(scene));
            VERIFY_IS_FALSE(ClickTextShowsCaret(scene));
        }

        // Positive control in the same scene: caret browsing turned on (test hook) is seen by both oracles.
        TestServices::WindowHelper->SetCaretBrowsingModeGlobal(true, false);
        VERIFY_IS_TRUE(TextIsKeyboardFocusable(scene));
        VERIFY_IS_TRUE(ClickTextShowsCaret(scene));
    }

    void CaretBrowsingDialogIntegrationTests::VerifyF7DialogDoNotAskAgainWithYesTogglesWithoutDialog()
    {
        TestCleanupWrapper cleanup;
        auto guard = MakeCaretBrowsingGuard();
        auto scene = LoadScene(ref new Platform::String(c_selectableText));

        // No without the checkbox: caret browsing stays off and the next F7 asks again.
        auto first = PressF7(scene, true);
        if (!first.dialog) { return; }
        ClickDialogButtonAndWaitForClose(scene, first.dialog, L"SecondaryButton");
        VERIFY_IS_FALSE(ClickTextShowsCaret(scene));

        auto second = PressF7(scene, true);
        if (!second.dialog) { return; }
        VERIFY_ARE_EQUAL(3, second.contentChildren);
        CheckBox^ checkBox = nullptr;
        RunOnUIThread([&]() { checkBox = dynamic_cast<CheckBox^>(DialogContent(second.dialog)->FindName(L"notPopAgainCheckBox")); });
        VERIFY_IS_NOT_NULL(checkBox);
        if (!checkBox) { return; }
        ClickAndWait(checkBox);
        ClickDialogButtonAndWaitForClose(scene, second.dialog, L"PrimaryButton");
        VERIFY_IS_TRUE(ClickTextShowsCaret(scene));

        // "Do not ask again" + Yes: each F7 toggles caret browsing directly.
        PressF7(scene, false);
        VERIFY_IS_FALSE(ClickTextShowsCaret(scene));
        PressF7(scene, false);
        VERIFY_IS_TRUE(ClickTextShowsCaret(scene));
    }

    void CaretBrowsingDialogIntegrationTests::VerifyF7WithoutSelectableTextShowsNoDialog()
    {
        TestCleanupWrapper cleanup;
        auto guard = MakeCaretBrowsingGuard();
        auto scene = LoadScene(
            L"<TextBlock Text='Not selectable'/>"
            L"<RichTextBlock IsTextSelectionEnabled='False'><Paragraph>Not selectable either</Paragraph></RichTextBlock>"
            L"<Border Width='20' Height='20'/>"
            L"<Grid><Border><StackPanel><TextBlock x:Name='deep' Text='Deep text'/></StackPanel></Border></Grid>");

        PressF7(scene, false);
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(scene.button, FocusManager::GetFocusedElement(scene.root->XamlRoot)));
            safe_cast<TextBlock^>(scene.root->FindName(L"deep"))->IsTextSelectionEnabled = true;
        });
        TestServices::WindowHelper->WaitForIdle();

        // Positive control: a selectable TextBlock nested three levels deep is found.
        auto info = PressF7(scene, true);
        if (!info.dialog) { return; }
        VERIFY_ARE_EQUAL(3, info.contentChildren);
        ClickDialogButtonAndWaitForClose(scene, info.dialog, L"SecondaryButton");
    }

    void CaretBrowsingDialogIntegrationTests::VerifyF7WithUnlinkedRichTextBlockOverflowShowsDialog()
    {
        TestCleanupWrapper cleanup;
        auto guard = MakeCaretBrowsingGuard();
        auto scene = LoadScene(
            L"<RichTextBlockOverflow/>"
            L"<TextBlock x:Name='text' Text='Selectable' IsTextSelectionEnabled='True'/>");

        // The search for selectable text visits the overflow, which has no RichTextBlock linked to it.
        auto info = PressF7(scene, true);
        if (!info.dialog) { return; }
        VERIFY_ARE_EQUAL(3, info.contentChildren);
        ClickDialogButtonAndWaitForClose(scene, info.dialog, L"SecondaryButton");
    }

}}}}}}