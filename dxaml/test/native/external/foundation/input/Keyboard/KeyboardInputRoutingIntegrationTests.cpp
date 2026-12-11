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

namespace
{
    // Presses a key sequence; if the injection fails part-way, releases the keys it may have left pressed.
    void PressKeySequenceReleasingOnFailure(const wchar_t* sequence, const wchar_t* releaseSequence)
    {
        bool completed = false;
        auto releaseKeys = wil::scope_exit([&]()
        {
            if (!completed)
            {
                try
                {
                    TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(releaseSequence));
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing the keys of a failed key sequence failed.");
                }
            }
        });
        TestServices::KeyboardHelper->PressKeySequence(ref new Platform::String(sequence));
        completed = true;
    }

    bool IsWindowOrDescendant(HWND window, HWND candidate)
    {
        return candidate != nullptr && (candidate == window || ::IsChild(window, candidate));
    }
}

void KeyboardInputRoutingIntegrationTests::KeysReachWindowedPopupWithWin32Focus()
{
    TestCleanupWrapper cleanup;

    // Written on the UI thread by the handlers on the button inside the popup.
    struct PopupKeyLog
    {
        unsigned int aKeyUpCount = 0;
        unsigned int fKeyUpCount = 0;
        unsigned int contextRequestedCount = 0;
        unsigned int rightTappedCount = 0;
        HWND aKeyUpFocus = nullptr;
        HWND fKeyUpFocus = nullptr;
        HWND contextRequestedFocus = nullptr;
        HWND rightTappedFocus = nullptr;
        bool fKeyUpMenuKeyDown = false;
        bool rightTappedByMouse = false;
        IUnknown* rightTappedSource = nullptr;
        std::shared_ptr<Event> aKeyUpEvent = std::make_shared<Event>();
        std::shared_ptr<Event> fKeyUpEvent = std::make_shared<Event>();
        std::shared_ptr<Event> contextRequestedEvent = std::make_shared<Event>();
        std::shared_ptr<Event> rightTappedEvent = std::make_shared<Event>();
    };

    auto log = std::make_shared<PopupKeyLog>();
    xaml_controls::Button^ popupButton = nullptr;
    xaml_primitives::Popup^ popup = nullptr;
    IUnknown* popupButtonIdentity = nullptr;
    HWND popupWindow = nullptr;
    HWND mainFocusWindow = nullptr;
    bool win32FocusMoved = false;

    auto keyUpRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, KeyUpEvent);
    auto rightTappedRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, RightTappedEvent);
    auto contextRequestedRegistration = CreateSafeEventRegistration(xaml::UIElement, ContextRequested);

    auto restoreState = wil::scope_exit([&]()
    {
        try
        {
            if (contextRequestedRegistration.IsAttached()) { contextRequestedRegistration.Detach(); }
            if (rightTappedRegistration.IsAttached()) { rightTappedRegistration.Detach(); }
            if (keyUpRegistration.IsAttached()) { keyUpRegistration.Detach(); }
        }
        catch (...)
        {
            LOG_OUTPUT(L"Detaching the popup button's handlers failed.");
        }

        if (win32FocusMoved)
        {
            RunCleanupStepOnUIThread([&]()
            {
                if (mainFocusWindow != nullptr && ::IsWindow(mainFocusWindow))
                {
                    ::SetFocus(mainFocusWindow);
                }
            });
        }

        RunCleanupStepOnUIThread([&]()
        {
            if (popup)
            {
                popup->IsOpen = false;
            }
        });
    });

    RunOnUIThread([&]()
    {
        auto root = ref new xaml_controls::StackPanel();
        auto mainButton = ref new xaml_controls::Button();
        mainButton->Content = ref new Platform::String(L"Main");
        root->Children->Append(mainButton);

        popupButton = ref new xaml_controls::Button();
        popupButton->Content = ref new Platform::String(L"P");
        auto popupContent = ref new xaml_controls::StackPanel();
        popupContent->Width = 200;
        popupContent->Height = 120;
        popupContent->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);
        popupContent->Children->Append(popupButton);

        // Not light-dismiss, so moving the Win32 focus to the popup's window does not close it.
        popup = ref new xaml_primitives::Popup();
        popup->ShouldConstrainToRootBounds = false;
        popup->IsLightDismissEnabled = false;
        popup->HorizontalOffset = 20;
        popup->VerticalOffset = 60;
        popup->Child = popupContent;
        root->Children->Append(popup);

        TestServices::WindowHelper->WindowContent = root;
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]() { popup->IsOpen = true; });
    TestServices::WindowHelper->WaitForIdle();

    bool isOpen = false;
    bool isConstrained = true;
    RunOnUIThread([&]()
    {
        isOpen = popup->IsOpen;
        isConstrained = popup->IsConstrainedToRootBounds;
        popupWindow = reinterpret_cast<HWND>(TestServices::WindowHelper->Popup_GetWindow(popup));
        popupButtonIdentity = IdentityOf(popupButton);
    });
    VERIFY_IS_TRUE(isOpen);
    VERIFY_IS_FALSE(isConstrained, L"The popup is windowed, so it has its own window and content island.");
    VERIFY_IS_NOT_NULL(popupWindow);

    keyUpRegistration.Attach(popupButton, ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
    {
        const HWND focus = ::GetFocus();
        const bool menuKeyDown = args->KeyStatus.IsMenuKeyDown;
        switch (args->Key)
        {
        case ::Windows::System::VirtualKey::A:
            ++log->aKeyUpCount;
            log->aKeyUpFocus = focus;
            log->aKeyUpEvent->Set();
            break;
        case ::Windows::System::VirtualKey::F:
            ++log->fKeyUpCount;
            log->fKeyUpFocus = focus;
            log->fKeyUpMenuKeyDown = menuKeyDown;
            log->fKeyUpEvent->Set();
            break;
        default:
            break;
        }
    }));
    rightTappedRegistration.Attach(popupButton, ref new xaml_input::RightTappedEventHandler([log](Platform::Object^, xaml_input::RightTappedRoutedEventArgs^ args)
    {
        ++log->rightTappedCount;
        log->rightTappedFocus = ::GetFocus();
        log->rightTappedByMouse = (args->PointerDeviceType == Microsoft::UI::Input::PointerDeviceType::Mouse);
        log->rightTappedSource = IdentityOf(args->OriginalSource);
        log->rightTappedEvent->Set();
    }));
    contextRequestedRegistration.Attach(popupButton, ref new ::Windows::Foundation::TypedEventHandler<xaml::UIElement^, xaml_input::ContextRequestedEventArgs^>([log](xaml::UIElement^, xaml_input::ContextRequestedEventArgs^)
    {
        ++log->contextRequestedCount;
        log->contextRequestedFocus = ::GetFocus();
        log->contextRequestedEvent->Set();
    }));

    FocusTestHelper::EnsureFocus(popupButton, xaml::FocusState::Keyboard);
    TestServices::WindowHelper->WaitForIdle();

    HWND focusWindow = nullptr;
    RunOnUIThread([&]() { focusWindow = ::GetFocus(); });
    LOG_OUTPUT(L"Popup window 0x%p, Win32 focus 0x%p with Xaml focus on the popup's button.", popupWindow, focusWindow);
    VERIFY_IS_NOT_NULL(focusWindow);
    VERIFY_IS_FALSE(IsWindowOrDescendant(popupWindow, focusWindow), L"Xaml keeps the Win32 focus on the main island when it focuses an element in a windowed popup.");
    mainFocusWindow = focusWindow;

    LOG_OUTPUT(L"Control: the context menu key with the Win32 focus on the main island raises ContextRequested only.");
    PressKeySequenceReleasingOnFailure(L"$d$_apps#$u$_apps", L"$u$_apps");
    const bool controlContextRequested = log->contextRequestedEvent->WaitForNoThrow(log->contextRequestedEvent->Timeout);
    const bool controlRightTapped = log->rightTappedEvent->WaitForNoThrow(std::chrono::milliseconds(1000));
    TestServices::WindowHelper->WaitForIdle();
    PopupKeyLog controlSnapshot;
    RunOnUIThread([&]() { controlSnapshot = *log; });
    VERIFY_IS_TRUE(controlContextRequested);
    VERIFY_IS_FALSE(controlRightTapped);
    VERIFY_ARE_EQUAL(1u, controlSnapshot.contextRequestedCount);
    VERIFY_ARE_EQUAL(0u, controlSnapshot.rightTappedCount, L"The main island does not turn the context menu key into a RightTapped.");

    // Xaml never gives the Win32 focus to a windowed popup's window itself, so the test does.
    auto ensurePopupWin32Focus = [&]()
    {
        HWND focus = nullptr;
        IUnknown* xamlFocus = nullptr;
        RunOnUIThread([&]()
        {
            focus = ::GetFocus();
            if (!IsWindowOrDescendant(popupWindow, focus))
            {
                win32FocusMoved = true;
                ::SetFocus(popupWindow);
            }
        });
        TestServices::WindowHelper->WaitForIdle();
        RunOnUIThread([&]()
        {
            focus = ::GetFocus();
            xamlFocus = IdentityOf(xaml_input::FocusManager::GetFocusedElement(popupButton->XamlRoot));
        });
        LOG_OUTPUT(L"Win32 focus 0x%p, popup window 0x%p: focus %s the popup's window.", focus, popupWindow, IsWindowOrDescendant(popupWindow, focus) ? L"is in" : L"is NOT in");
        VERIFY_IS_TRUE(IsWindowOrDescendant(popupWindow, focus));
        VERIFY_ARE_EQUAL(popupButtonIdentity, xamlFocus, L"Moving the Win32 focus keeps the Xaml focus on the popup's button.");
    };

    ensurePopupWin32Focus();
    LOG_OUTPUT(L"A with the Win32 focus on the popup's window.");
    PressKeySequenceReleasingOnFailure(L"$d$_a#$u$_a", L"$u$_a");
    const bool aKeyUp = log->aKeyUpEvent->WaitForNoThrow(log->aKeyUpEvent->Timeout);

    ensurePopupWin32Focus();
    LOG_OUTPUT(L"Alt+F with the Win32 focus on the popup's window.");
    PressKeySequenceReleasingOnFailure(L"$d$_alt#$d$_f#$u$_f#$u$_alt", L"$u$_f#$u$_alt");
    const bool fKeyUp = log->fKeyUpEvent->WaitForNoThrow(log->fKeyUpEvent->Timeout);

    ensurePopupWin32Focus();
    LOG_OUTPUT(L"Context menu key with the Win32 focus on the popup's window.");
    log->contextRequestedEvent->Reset();
    PressKeySequenceReleasingOnFailure(L"$d$_apps#$u$_apps", L"$u$_apps");
    const bool contextRequested = log->contextRequestedEvent->WaitForNoThrow(log->contextRequestedEvent->Timeout);
    const bool rightTapped = log->rightTappedEvent->WaitForNoThrow(log->rightTappedEvent->Timeout);
    TestServices::WindowHelper->WaitForIdle();

    PopupKeyLog snapshot;
    RunOnUIThread([&]() { snapshot = *log; });
    LOG_OUTPUT(L"Popup KeyUp counts: A=%u, F=%u (menu key down %d).", snapshot.aKeyUpCount, snapshot.fKeyUpCount, snapshot.fKeyUpMenuKeyDown);
    LOG_OUTPUT(L"Win32 focus at KeyUp: A=0x%p, F=0x%p; at ContextRequested 0x%p; at RightTapped 0x%p (count %u).",
        snapshot.aKeyUpFocus, snapshot.fKeyUpFocus, snapshot.contextRequestedFocus, snapshot.rightTappedFocus, snapshot.rightTappedCount);

    VERIFY_IS_TRUE(aKeyUp);
    VERIFY_ARE_EQUAL(1u, snapshot.aKeyUpCount);
    VERIFY_IS_TRUE(IsWindowOrDescendant(popupWindow, snapshot.aKeyUpFocus), L"A's key-up was delivered while the popup's window had the Win32 focus.");

    VERIFY_IS_TRUE(fKeyUp);
    VERIFY_ARE_EQUAL(1u, snapshot.fKeyUpCount);
    VERIFY_IS_TRUE(snapshot.fKeyUpMenuKeyDown, L"F was released while Alt was held.");
    VERIFY_IS_TRUE(IsWindowOrDescendant(popupWindow, snapshot.fKeyUpFocus));

    VERIFY_IS_TRUE(contextRequested);
    VERIFY_ARE_EQUAL(2u, snapshot.contextRequestedCount);
    VERIFY_IS_TRUE(IsWindowOrDescendant(popupWindow, snapshot.contextRequestedFocus));
    VERIFY_IS_TRUE(rightTapped, L"The unhandled context menu key on the popup's island raises a RightTapped.");
    VERIFY_ARE_EQUAL(1u, snapshot.rightTappedCount);
    VERIFY_IS_TRUE(snapshot.rightTappedByMouse, L"The RightTapped raised for the context menu key reports a mouse.");
    VERIFY_ARE_EQUAL(popupButtonIdentity, snapshot.rightTappedSource, L"The RightTapped is raised on the focused element.");
    VERIFY_IS_TRUE(IsWindowOrDescendant(popupWindow, snapshot.rightTappedFocus));
}

}
