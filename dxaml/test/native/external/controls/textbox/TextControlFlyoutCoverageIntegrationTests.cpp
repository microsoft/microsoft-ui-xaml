// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "TextControlFlyoutCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <KeyboardInjectionOverride.h>
#include <TextCoverageTestHelpers.h>
#include <ControlHelper.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace TextCoverageTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    namespace
    {
        struct FlyoutUnderTest
        {
            xaml_controls::Flyout^ flyout = nullptr;
            xaml_controls::Button^ inside = nullptr;
        };

        // A ContextFlyout holding one Button, attached to owner before it is first opened.
        FlyoutUnderTest AttachContextFlyout(xaml::UIElement^ owner, xaml_primitives::FlyoutShowMode showMode)
        {
            FlyoutUnderTest result;
            result.inside = ref new xaml_controls::Button();
            result.inside->Content = L"Inside";
            result.flyout = ref new xaml_controls::Flyout();
            result.flyout->ShowMode = showMode;
            result.flyout->Content = result.inside;
            owner->ContextFlyout = result.flyout;
            return result;
        }

        struct KeyPressOutcome
        {
            bool closed = false;
            int insideClicks = -1;
            bool focusOnExpected = false;
        };

        // Right-clicks owner, focuses the Button inside the opened flyout and presses the A key.
        KeyPressOutcome RightClickThenPressA(xaml::FrameworkElement^ owner, const FlyoutUnderTest& target, Platform::Object^ expectedFocus)
        {
            KeyPressOutcome outcome;
            auto opened = std::make_shared<Event>();
            auto closed = std::make_shared<Event>();
            auto clicks = std::make_shared<int>(0);
            auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
            auto closedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);
            auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);
            RunOnUIThread([&]()
            {
                openedRegistration.Attach(target.flyout, [opened]() { opened->Set(); });
                closedRegistration.Attach(target.flyout, [closed]() { closed->Set(); });
                clickRegistration.Attach(target.inside, [clicks]() { ++*clicks; });
            });
            auto flyout = target.flyout;
            auto hideOnExit = wil::scope_exit([flyout]()
            {
                try { RunOnUIThread([flyout]() { flyout->Hide(); }); } catch (...) {}
            });

            TestServices::InputHelper->ClickMouseButton(MouseButton::Right, owner);
            opened->WaitForNoThrow(std::chrono::milliseconds(5000));
            VERIFY_IS_TRUE(opened->HasFired());
            if (!opened->HasFired())
            {
                return outcome;
            }
            TestServices::WindowHelper->WaitForIdle();
            FocusTestHelper::EnsureFocus(target.inside, xaml::FocusState::Keyboard);

            {
                KeyboardInjectionIgnoreEventWaitOverride keyboardOverride;
                TestServices::KeyboardHelper->PressKeySequence(L"a");
            }
            closed->WaitForNoThrow(std::chrono::milliseconds(3000));
            TestServices::WindowHelper->WaitForIdle();

            outcome.closed = closed->HasFired();
            RunOnUIThread([&]()
            {
                auto focused = xaml_input::FocusManager::GetFocusedElement(owner->XamlRoot);
                outcome.focusOnExpected = ControlHelper::AreSameObject(focused, expectedFocus);
                LOG_OUTPUT(L"Owner %s: closed=%d isOpen=%d focusOnExpected=%d", owner->GetType()->FullName->Data(), outcome.closed, target.flyout->IsOpen,
                    outcome.focusOnExpected);
            });
            outcome.insideClicks = *clicks;
            return outcome;
        }
    }

    bool TextControlFlyoutCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool TextControlFlyoutCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool TextControlFlyoutCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void TextControlFlyoutCoverageIntegrationTests::VerifyUnhandledKeyDismissesTransientContextFlyoutForEachTextOwner()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        xaml_controls::TextBlock^ textBlock = nullptr;
        xaml_controls::RichTextBlock^ richTextBlock = nullptr;
        xaml_controls::RichTextBlockOverflow^ overflow = nullptr;
        xaml_controls::TextBlock^ standardOwner = nullptr;
        // Owner, its flyout and the element that must have focus once the key dismissed the flyout.
        std::vector<std::tuple<xaml::FrameworkElement^, FlyoutUnderTest, xaml::FrameworkElement^>> transientOwners;
        FlyoutUnderTest standard;

        RunOnUIThread([&]()
        {
            auto root = safe_cast<xaml_controls::StackPanel^>(xaml_markup::XamlReader::Load(
                L"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"    Width='200' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"  <TextBox x:Name='textBox' Text='box text'/>"
                L"  <TextBlock x:Name='textBlock' Text='Selectable text block' IsTextSelectionEnabled='True' Margin='0,10,0,0'/>"
                L"  <RichTextBlock x:Name='richTextBlock' IsTextSelectionEnabled='True' Height='40' Margin='0,10,0,0'>"
                L"    <Paragraph>one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen"
                L"      nineteen twenty twenty-one twenty-two twenty-three twenty-four twenty-five twenty-six twenty-seven twenty-eight</Paragraph>"
                L"  </RichTextBlock>"
                L"  <RichTextBlockOverflow x:Name='overflow' Height='60'/>"
                L"  <TextBlock x:Name='standardOwner' Text='Standard owner' IsTextSelectionEnabled='True' Margin='0,10,0,0'/>"
                L"</StackPanel>"));
            textBox = safe_cast<xaml_controls::TextBox^>(root->FindName(L"textBox"));
            textBlock = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"textBlock"));
            richTextBlock = safe_cast<xaml_controls::RichTextBlock^>(root->FindName(L"richTextBlock"));
            overflow = safe_cast<xaml_controls::RichTextBlockOverflow^>(root->FindName(L"overflow"));
            standardOwner = safe_cast<xaml_controls::TextBlock^>(root->FindName(L"standardOwner"));
            richTextBlock->OverflowContentTarget = overflow;

            for (xaml::FrameworkElement^ owner : std::initializer_list<xaml::FrameworkElement^>{ textBox, textBlock, richTextBlock })
            {
                transientOwners.emplace_back(owner, AttachContextFlyout(owner, xaml_primitives::FlyoutShowMode::Transient), owner);
            }
            // The overflow shares the RichTextBlock's flyout (as the default text flyout is shared); its selection, and
            // so the focus after dismissal, belongs to the RichTextBlock.
            // Not tested: a transient ContextFlyout set only on the RichTextBlockOverflow stays open after an unhandled key
            // although the key is consumed (TextControlFlyoutHelper::DismissAllFlyoutsForOwner dismisses only the master
            // RichTextBlock's flyouts for an overflow owner). Once fixed, give the overflow its own flyout and assert it closes.
            auto sharedFlyout = std::get<1>(transientOwners.back());
            overflow->ContextFlyout = sharedFlyout.flyout;
            transientOwners.emplace_back(overflow, sharedFlyout, richTextBlock);
            standard = AttachContextFlyout(standardOwner, xaml_primitives::FlyoutShowMode::Standard);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();
        EnsureForegroundWindow();

        RunOnUIThread([&]() { VERIFY_IS_TRUE(richTextBlock->HasOverflowContent); });

        for (auto& entry : transientOwners)
        {
            auto outcome = RightClickThenPressA(std::get<0>(entry), std::get<1>(entry), std::get<2>(entry));
            VERIFY_IS_TRUE(outcome.closed);
            VERIFY_ARE_EQUAL(0, outcome.insideClicks);
            VERIFY_IS_TRUE(outcome.focusOnExpected);
            RunOnUIThread([&]() { VERIFY_IS_FALSE(std::get<1>(entry).flyout->IsOpen); });
        }

        RunOnUIThread([&]() { VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(L"box text", textBox->Text)); });

        LOG_OUTPUT(L"Control: a Standard ContextFlyout stays open when the same key is pressed.");
        auto standardOutcome = RightClickThenPressA(standardOwner, standard, standard.inside);
        VERIFY_IS_FALSE(standardOutcome.closed);
        VERIFY_ARE_EQUAL(0, standardOutcome.insideClicks);
        VERIFY_IS_TRUE(standardOutcome.focusOnExpected);
    }

}}}}}}
