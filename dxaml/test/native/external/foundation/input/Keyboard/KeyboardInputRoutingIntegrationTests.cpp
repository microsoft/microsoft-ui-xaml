// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "KeyboardInputRoutingIntegrationTests.h"
#include <XamlTailored.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <FocusTestHelper.h>
#include <HostingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

bool KeyboardInputRoutingIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool KeyboardInputRoutingIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool KeyboardInputRoutingIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void KeyboardInputRoutingIntegrationTests::UnmodifiedKeyDismissesTransientTextControlFlyout()
{
    TestCleanupWrapper cleanup;

    struct FlyoutLog
    {
        int contextMenuOpeningCount = 0;
        int openedCount = 0;
        int closedCount = 0;
        int downKeyCount = 0;
        int aKeyCount = 0;
        std::shared_ptr<Event> openedEvent = std::make_shared<Event>();
        std::shared_ptr<Event> closedEvent = std::make_shared<Event>();
    };

    auto log = std::make_shared<FlyoutLog>();
    xaml_controls::TextBox^ textBox = nullptr;
    xaml_controls::MenuFlyout^ flyout = nullptr;
    xaml_controls::MenuFlyoutItem^ firstItem = nullptr;
    xaml_controls::MenuFlyoutItem^ secondItem = nullptr;
    IUnknown* secondItemIdentity = nullptr;
    IUnknown* textBoxIdentity = nullptr;
    auto firstItemKeyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyDownEvent);
    auto secondItemKeyDownRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyDownEvent);

    auto contextMenuOpeningRegistration = CreateSafeEventRegistration(xaml_controls::TextBox, ContextMenuOpening);
    auto openedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Opened);
    auto closedRegistration = CreateSafeEventRegistration(xaml_primitives::FlyoutBase, Closed);

    auto hideFlyout = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                const HRESULT hr = CallAndGetHResult([&]()
                {
                    if (flyout)
                    {
                        flyout->Hide();
                    }
                });
                if (FAILED(hr))
                {
                    LOG_OUTPUT(L"Hiding the flyout failed: 0x%08X", hr);
                }
            });
        }
        catch (...)
        {
            LOG_OUTPUT(L"Hiding the flyout during cleanup failed.");
        }
    });

    RunOnUIThread([&]()
    {
        auto root = ref new xaml_controls::StackPanel();
        textBox = ref new xaml_controls::TextBox();
        textBox->Width = 200;
        textBox->Margin = xaml::ThicknessHelper::FromLengths(16, 16, 0, 0);
        textBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;

        // The flyout's ShowMode when the TextBox first shows it is what makes it a transient text control flyout.
        flyout = ref new xaml_controls::MenuFlyout();
        flyout->ShowMode = xaml_primitives::FlyoutShowMode::Transient;
        firstItem = ref new xaml_controls::MenuFlyoutItem();
        firstItem->Text = L"First";
        secondItem = ref new xaml_controls::MenuFlyoutItem();
        secondItem->Text = L"Second";
        flyout->Items->Append(firstItem);
        flyout->Items->Append(secondItem);
        textBox->ContextFlyout = flyout;

        contextMenuOpeningRegistration.Attach(textBox, ref new xaml_controls::ContextMenuOpeningEventHandler([log](Platform::Object^, xaml_controls::ContextMenuEventArgs^)
        {
            ++log->contextMenuOpeningCount;
        }));
        openedRegistration.Attach(flyout, [log]() { ++log->openedCount; log->openedEvent->Set(); });
        closedRegistration.Attach(flyout, [log]() { ++log->closedCount; log->closedEvent->Set(); });

        root->Children->Append(textBox);
        TestServices::WindowHelper->WindowContent = root;
    });
    TestServices::WindowHelper->WaitForIdle();

    // Handlers added with handledEventsToo, so that keys the menu items handle are recorded too.
    auto keyDownHandler = ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
    {
        if (args->Key == ::Windows::System::VirtualKey::Down)
        {
            ++log->downKeyCount;
        }
        else if (args->Key == ::Windows::System::VirtualKey::A)
        {
            ++log->aKeyCount;
        }
    });
    firstItemKeyDownRegistration.Attach(firstItem, keyDownHandler);
    secondItemKeyDownRegistration.Attach(secondItem, keyDownHandler);

    RunOnUIThread([&]()
    {
        secondItemIdentity = IdentityOf(secondItem);
        textBoxIdentity = IdentityOf(textBox);
    });

    FocusTestHelper::EnsureFocus(textBox, xaml::FocusState::Keyboard);
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"Shift+F10 shows the TextBox's context flyout through the text control flyout path.");
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift#$d$_f10#$u$_f10#$u$_shift");
    log->openedEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, log->contextMenuOpeningCount, L"Text controls raise ContextMenuOpening before showing their flyout.");
    VERIFY_ARE_EQUAL(1, log->openedCount);

    FocusTestHelper::EnsureFocus(firstItem, xaml::FocusState::Keyboard);
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"Down is handled by the menu item: the flyout stays open and focus moves to the second item.");
    TestServices::KeyboardHelper->Down();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, log->downKeyCount);
    bool isOpen = false;
    IUnknown* focused = nullptr;
    RunOnUIThread([&]()
    {
        isOpen = flyout->IsOpen;
        focused = IdentityOf(xaml_input::FocusManager::GetFocusedElement(textBox->XamlRoot));
    });
    VERIFY_IS_TRUE(isOpen);
    VERIFY_ARE_EQUAL(secondItemIdentity, focused);

    LOG_OUTPUT(L"Shift+A is unhandled but modified: the flyout stays open.");
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_shift#$d$_a#$u$_a#$u$_shift");
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(1, log->aKeyCount, L"The modified key should reach the focused menu item.");
    VERIFY_ARE_EQUAL(0, log->closedCount);
    RunOnUIThread([&]() { isOpen = flyout->IsOpen; });
    VERIFY_IS_TRUE(isOpen);

    LOG_OUTPUT(L"A is unhandled and unmodified: it dismisses the flyout and is not typed into the TextBox.");
    TestServices::KeyboardHelper->PressKeySequence(L"$d$_a#$u$_a");
    log->closedEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();
    VERIFY_ARE_EQUAL(2, log->aKeyCount);
    VERIFY_ARE_EQUAL(1, log->closedCount);
    VERIFY_ARE_EQUAL(1, log->openedCount);
    unsigned int textLength = 0;
    RunOnUIThread([&]()
    {
        isOpen = flyout->IsOpen;
        focused = IdentityOf(xaml_input::FocusManager::GetFocusedElement(textBox->XamlRoot));
        Platform::String^ text = textBox->Text;
        textLength = (text == nullptr) ? 0 : text->Length();
    });
    VERIFY_IS_FALSE(isOpen);
    VERIFY_ARE_EQUAL(textBoxIdentity, focused, L"Dismissing the flyouts focuses their owner.");
    VERIFY_ARE_EQUAL(0u, textLength, L"The dismissing key is marked handled, so its character is not typed into the refocused TextBox.");
}

}
