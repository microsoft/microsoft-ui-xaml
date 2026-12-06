// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "JupiterControlInjectedMessageTests.h"
#include <XamlTailored.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <FocusTestHelper.h>

// The handled result of an injected window message is only available from IXamlTestHooks::InjectWindowMessage
// (WindowHelper::InjectWindowMessage drops it).
#include <HostingCoverageXamlTestHooks.h>
#include <HostingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace Microsoft::UI::Xaml::Tests::Foundation::Input {

namespace
{
    using XamlTestHooks = HostingCoverageXamlTestHooks::IXamlTestHooks;
    using AbiLastInputDeviceType = ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType;

    // lParam of a first key-down of 'A': repeat count 1, scan code 0x1E.
    const UINT c_keyDownLParam = 0x001E0001;
    // lParam of the matching key-up: previous key state and transition state set.
    const UINT c_keyUpLParam = 0xC01E0001;
    // Same key-up, with the extended-key flag set.
    const UINT c_extendedKeyUpLParam = 0xC11E0001;
    const UINT c_scanCodeA = 0x1E;

    wrl::ComPtr<::ABI::Microsoft::UI::Xaml::IXamlRoot> GetAbiXamlRoot(xaml::UIElement^ element)
    {
        wrl::ComPtr<::ABI::Microsoft::UI::Xaml::IXamlRoot> abiXamlRoot;
        xaml::XamlRoot^ xamlRoot = element->XamlRoot;
        if (xamlRoot != nullptr)
        {
            (void)reinterpret_cast<IInspectable*>(xamlRoot)->QueryInterface(IID_PPV_ARGS(&abiXamlRoot));
        }
        return abiXamlRoot;
    }

    bool InjectAndLog(XamlTestHooks* hooks, ::ABI::Microsoft::UI::Xaml::IXamlRoot* xamlRoot, UINT msg, UINT wParam, UINT lParam, const wchar_t* label)
    {
        const BOOLEAN handled = hooks->InjectWindowMessage(msg, wParam, lParam, xamlRoot);
        LOG_OUTPUT(L"Injected %s (msg=0x%04X wParam=0x%X lParam=0x%08X): handled=%d", label, msg, wParam, lParam, static_cast<int>(handled));
        return !!handled;
    }

    struct KeyRecord
    {
        void Record(xaml_input::KeyRoutedEventArgs^ args)
        {
            ++count;
            key = args->Key;
            const auto status = args->KeyStatus;
            repeatCount = status.RepeatCount;
            scanCode = status.ScanCode;
            isExtendedKey = status.IsExtendedKey;
            isMenuKeyDown = status.IsMenuKeyDown;
            wasKeyDown = status.WasKeyDown;
            isKeyReleased = status.IsKeyReleased;
            originalSource = IdentityOf(args->OriginalSource);
        }

        int count = 0;
        ::Windows::System::VirtualKey key = ::Windows::System::VirtualKey::None;
        unsigned int repeatCount = 0;
        unsigned int scanCode = 0;
        bool isExtendedKey = false;
        bool isMenuKeyDown = false;
        bool wasKeyDown = false;
        bool isKeyReleased = false;
        IUnknown* originalSource = nullptr;
    };

    struct InjectedInputLog
    {
        int previewKeyDownCount = 0;
        KeyRecord keyDown;
        KeyRecord keyUp;
        bool markKeyUpHandled = false;
        int pointerEventCount = 0;
    };

    void VerifyKeyRecord(const KeyRecord& record, bool expectKeyUp, bool expectExtended, IUnknown* expectedSource)
    {
        VERIFY_ARE_EQUAL(::Windows::System::VirtualKey::A, record.key);
        VERIFY_ARE_EQUAL(1u, record.repeatCount, L"RepeatCount comes from lParam bits 0-15.");
        VERIFY_ARE_EQUAL(c_scanCodeA, record.scanCode, L"ScanCode comes from lParam bits 16-23.");
        VERIFY_ARE_EQUAL(expectExtended, record.isExtendedKey, L"IsExtendedKey comes from lParam bit 24.");
        VERIFY_IS_FALSE(record.isMenuKeyDown);
        VERIFY_ARE_EQUAL(expectKeyUp, record.wasKeyDown);
        VERIFY_ARE_EQUAL(expectKeyUp, record.isKeyReleased);
        VERIFY_ARE_EQUAL(expectedSource, record.originalSource, L"The focused Button should be the OriginalSource.");
    }
}

bool JupiterControlInjectedMessageTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool JupiterControlInjectedMessageTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool JupiterControlInjectedMessageTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void JupiterControlInjectedMessageTests::InjectedKeyAndCaptureMessagesRouteThroughJupiterControl()
{
    // The default cleanup also resets the last input device to None (WindowHelper::ResetWindowContentAndWaitForIdle).
    TestCleanupWrapper cleanup;

    auto log = std::make_shared<InjectedInputLog>();
    xaml_controls::Button^ button = nullptr;
    xaml_controls::Border^ border = nullptr;

    auto previewKeyDownRegistration = CreateSafeEventRegistration(xaml_controls::Button, PreviewKeyDown);
    auto keyDownRegistration = CreateSafeEventRegistration(xaml_controls::Button, KeyDown);
    auto keyUpRegistration = CreateSafeEventRegistration(xaml_controls::Button, KeyUp);
    auto captureLostRegistration = CreateSafeEventRegistration(xaml_controls::Border, PointerCaptureLost);
    auto pointerReleasedRegistration = CreateSafeEventRegistration(xaml_controls::Border, PointerReleased);
    auto pointerCanceledRegistration = CreateSafeEventRegistration(xaml_controls::Border, PointerCanceled);
    auto pointerExitedRegistration = CreateSafeEventRegistration(xaml_controls::Border, PointerExited);

    RunOnUIThread([&]()
    {
        auto panel = ref new xaml_controls::StackPanel();
        button = ref new xaml_controls::Button();
        button->Content = L"Injected key target";
        border = ref new xaml_controls::Border();
        border->Width = 100;
        border->Height = 50;
        panel->Children->Append(button);
        panel->Children->Append(border);
        TestServices::WindowHelper->WindowContent = panel;

        previewKeyDownRegistration.Attach(button, ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^)
        {
            ++log->previewKeyDownCount;
        }));
        keyDownRegistration.Attach(button, ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            log->keyDown.Record(args);
            args->Handled = true;
        }));
        keyUpRegistration.Attach(button, ref new xaml_input::KeyEventHandler([log](Platform::Object^, xaml_input::KeyRoutedEventArgs^ args)
        {
            log->keyUp.Record(args);
            args->Handled = log->markKeyUpHandled;
        }));

        auto pointerHandler = [log](Platform::Object^, xaml_input::PointerRoutedEventArgs^) { ++log->pointerEventCount; };
        captureLostRegistration.Attach(border, ref new xaml_input::PointerEventHandler(pointerHandler));
        pointerReleasedRegistration.Attach(border, ref new xaml_input::PointerEventHandler(pointerHandler));
        pointerCanceledRegistration.Attach(border, ref new xaml_input::PointerEventHandler(pointerHandler));
        pointerExitedRegistration.Attach(border, ref new xaml_input::PointerEventHandler(pointerHandler));
    });
    TestServices::WindowHelper->WaitForIdle();

    if (!TestServices::WindowHelper->IsFocusedWindow)
    {
        TestServices::WindowHelper->RestoreForegroundWindow();
        TestServices::WindowHelper->WaitForIdle();
    }
    FocusTestHelper::EnsureFocus(button, xaml::FocusState::Programmatic);
    TestServices::WindowHelper->WaitForIdle();

    // Injected messages are processed synchronously, so every step runs and is checked in one UI-thread callback.
    RunOnUIThread([&]()
    {
        auto hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
        auto xamlRoot = GetAbiXamlRoot(button);
        VERIFY_IS_NOT_NULL(hooks.Get(), L"IXamlTestHooks should be available on the UI thread.");
        VERIFY_IS_NOT_NULL(xamlRoot.Get(), L"The Button should have a XamlRoot.");
        if (!hooks || !xamlRoot)
        {
            return;
        }

        IUnknown* const buttonIdentity = IdentityOf(button);
        const auto lastInputMethod = [&]() { return static_cast<int>(hooks->GetLastInputMethod(xamlRoot.Get())); };
        const int mouse = static_cast<int>(::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Mouse);
        const int keyboard = static_cast<int>(::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Keyboard);

        hooks->SetLastInputMethod(::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Mouse, xamlRoot.Get());
        VERIFY_ARE_EQUAL(mouse, lastInputMethod());

        LOG_OUTPUT(L"A key-down message without a virtual key is ignored before key processing.");
        VERIFY_IS_FALSE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_KEYDOWN, 0, 0x00000001, L"WM_KEYDOWN VK 0"));
        VERIFY_ARE_EQUAL(0, log->previewKeyDownCount);
        VERIFY_ARE_EQUAL(0, log->keyDown.count);
        VERIFY_ARE_EQUAL(mouse, lastInputMethod(), L"An ignored key-down should not make the keyboard the last input device.");

        LOG_OUTPUT(L"A key-down of 'A' reaches the focused Button, whose KeyDown handler marks it handled.");
        VERIFY_IS_TRUE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_KEYDOWN, static_cast<UINT>(::Windows::System::VirtualKey::A), c_keyDownLParam, L"WM_KEYDOWN 'A'"));
        VERIFY_ARE_EQUAL(1, log->previewKeyDownCount);
        VERIFY_ARE_EQUAL(1, log->keyDown.count);
        VerifyKeyRecord(log->keyDown, false /* expectKeyUp */, false /* expectExtended */, buttonIdentity);
        VERIFY_ARE_EQUAL(0, log->keyUp.count);
        VERIFY_ARE_EQUAL(keyboard, lastInputMethod());

        LOG_OUTPUT(L"A key-up of 'A' raises KeyUp; the handler leaves it unhandled.");
        log->markKeyUpHandled = false;
        VERIFY_IS_FALSE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_KEYUP, static_cast<UINT>(::Windows::System::VirtualKey::A), c_keyUpLParam, L"WM_KEYUP 'A'"));
        VERIFY_ARE_EQUAL(1, log->keyUp.count);
        VerifyKeyRecord(log->keyUp, true /* expectKeyUp */, false /* expectExtended */, buttonIdentity);

        LOG_OUTPUT(L"An extended key-up of 'A' raises KeyUp; the handler marks it handled.");
        log->markKeyUpHandled = true;
        VERIFY_IS_TRUE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_KEYUP, static_cast<UINT>(::Windows::System::VirtualKey::A), c_extendedKeyUpLParam, L"WM_KEYUP extended 'A'"));
        VERIFY_ARE_EQUAL(2, log->keyUp.count);
        VerifyKeyRecord(log->keyUp, true /* expectKeyUp */, true /* expectExtended */, buttonIdentity);
        VERIFY_ARE_EQUAL(1, log->keyDown.count, L"Key-up messages should not raise KeyDown.");
        VERIFY_ARE_EQUAL(1, log->previewKeyDownCount, L"Key-up messages should not raise PreviewKeyDown.");

        LOG_OUTPUT(L"WM_CAPTURECHANGED is not used by Xaml: it is unhandled and raises nothing.");
        VERIFY_IS_FALSE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_CAPTURECHANGED, 0, 0, L"WM_CAPTURECHANGED"));
        VERIFY_ARE_EQUAL(0, log->pointerEventCount);
        VERIFY_ARE_EQUAL(1, log->previewKeyDownCount);
        VERIFY_ARE_EQUAL(1, log->keyDown.count);
        VERIFY_ARE_EQUAL(2, log->keyUp.count);
        VERIFY_ARE_EQUAL(keyboard, lastInputMethod(), L"WM_CAPTURECHANGED should not change the last input device.");
        VERIFY_ARE_EQUAL(buttonIdentity, IdentityOf(xaml_input::FocusManager::GetFocusedElement(button->XamlRoot)), L"Focus should stay on the Button.");
    });
}

void JupiterControlInjectedMessageTests::InjectedUpdateUIStateAndPaintMessagesAreProcessed()
{
    // The default cleanup also resets the last input device to None (WindowHelper::ResetWindowContentAndWaitForIdle).
    TestCleanupWrapper cleanup;

    xaml_controls::Border^ border = nullptr;
    auto sizeChangedEvent = std::make_shared<Event>();
    auto lastNewWidth = std::make_shared<double>(0.0);
    bool resizeRequested = false;
    auto sizeChangedRegistration = CreateSafeEventRegistration(xaml_controls::Border, SizeChanged);

    RunOnUIThread([&]()
    {
        auto panel = ref new xaml_controls::StackPanel();
        border = ref new xaml_controls::Border();
        border->Width = 100;
        border->Height = 50;
        border->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        panel->Children->Append(border);
        TestServices::WindowHelper->WindowContent = panel;
    });
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        auto hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
        auto xamlRoot = GetAbiXamlRoot(border);
        VERIFY_IS_NOT_NULL(hooks.Get(), L"IXamlTestHooks should be available on the UI thread.");
        VERIFY_IS_NOT_NULL(xamlRoot.Get(), L"The Border should have a XamlRoot.");
        if (!hooks || !xamlRoot)
        {
            return;
        }

        struct UIStateCase
        {
            const wchar_t* name;
            AbiLastInputDeviceType before;
            WORD action;
            WORD flags;
            AbiLastInputDeviceType expected;
        };

        // The hide-focus flag decides: clearing it shows keyboard focus cues (keyboard), setting it hides them (none).
        // A change without the hide-focus flag leaves the last input device alone, whatever else it changes.
        const UIStateCase cases[] =
        {
            { L"UIS_CLEAR HIDEFOCUS", ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Mouse, UIS_CLEAR, UISF_HIDEFOCUS, ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Keyboard },
            { L"UIS_SET HIDEFOCUS", ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Keyboard, UIS_SET, UISF_HIDEFOCUS, ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_None },
            { L"UIS_CLEAR HIDEACCEL", ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Touch, UIS_CLEAR, UISF_HIDEACCEL, ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Touch },
            { L"UIS_SET HIDEACCEL|ACTIVE", ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Pen, UIS_SET, UISF_HIDEACCEL | UISF_ACTIVE, ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Pen },
            { L"UIS_CLEAR HIDEFOCUS|HIDEACCEL", ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Mouse, UIS_CLEAR, UISF_HIDEFOCUS | UISF_HIDEACCEL, ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Keyboard },
            { L"UIS_SET HIDEFOCUS|HIDEACCEL", ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_Touch, UIS_SET, UISF_HIDEFOCUS | UISF_HIDEACCEL, ::ABI::Microsoft::UI::Xaml::Input::LastInputDeviceType_None },
        };

        for (const auto& uiStateCase : cases)
        {
            hooks->SetLastInputMethod(uiStateCase.before, xamlRoot.Get());
            VERIFY_ARE_EQUAL(static_cast<int>(uiStateCase.before), static_cast<int>(hooks->GetLastInputMethod(xamlRoot.Get())));

            const UINT wParam = static_cast<UINT>(MAKEWPARAM(uiStateCase.action, uiStateCase.flags));
            VERIFY_IS_FALSE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_UPDATEUISTATE, wParam, 0, uiStateCase.name),
                L"WM_UPDATEUISTATE should be reported unhandled so the host's default processing still runs.");

            const int actual = static_cast<int>(hooks->GetLastInputMethod(xamlRoot.Get()));
            LOG_OUTPUT(L"%s: last input device %d -> %d (expected %d)", uiStateCase.name, static_cast<int>(uiStateCase.before), actual, static_cast<int>(uiStateCase.expected));
            VERIFY_ARE_EQUAL(static_cast<int>(uiStateCase.expected), actual);
        }

        // Paint runs inline here, from a dispatcher callback rather than from inside a Xaml event handler.
        VERIFY_IS_TRUE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_PAINT, 0, 0, L"WM_PAINT (first)"));
        VERIFY_IS_TRUE(InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_PAINT, 0, 0, L"WM_PAINT (second)"));
        VERIFY_ARE_EQUAL(100.0, border->ActualWidth, L"Painting should not change layout.");

        sizeChangedRegistration.Attach(border, ref new xaml::SizeChangedEventHandler([sizeChangedEvent, lastNewWidth](Platform::Object^, xaml::SizeChangedEventArgs^ args)
        {
            *lastNewWidth = args->NewSize.Width;
            sizeChangedEvent->Set();
        }));
        border->Width = 160;
        resizeRequested = true;
    });

    if (!resizeRequested)
    {
        return;
    }

    LOG_OUTPUT(L"Layout and rendering should keep working after the injected paints.");
    sizeChangedEvent->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(160.0, *lastNewWidth);
        VERIFY_ARE_EQUAL(160.0, border->ActualWidth);
    });
}

}
