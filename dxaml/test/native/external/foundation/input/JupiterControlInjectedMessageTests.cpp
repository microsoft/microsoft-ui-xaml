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

    struct RightTappedRecord
    {
        int count = 0;
        IUnknown* originalSource = nullptr;
        Microsoft::UI::Input::PointerDeviceType deviceType = Microsoft::UI::Input::PointerDeviceType::Touch;
        ::Windows::Foundation::Point inSender{};
        ::Windows::Foundation::Point inPanel{};
        ::Windows::Foundation::Point inRoot{};
    };

    struct ContextMenuLog
    {
        RightTappedRecord target;
        RightTappedRecord textBlock;
        RightTappedRecord panel;
        bool markTargetHandled = false;
        int clickCount = 0;
    };

    void RecordRightTapped(RightTappedRecord& record, Platform::Object^ sender, Platform::WeakReference weakPanel, xaml_input::RightTappedRoutedEventArgs^ args)
    {
        ++record.count;
        record.originalSource = IdentityOf(args->OriginalSource);
        record.deviceType = args->PointerDeviceType;
        if (auto senderElement = dynamic_cast<xaml::UIElement^>(sender))
        {
            record.inSender = args->GetPosition(senderElement);
        }
        if (auto panel = weakPanel.Resolve<xaml::UIElement>())
        {
            record.inPanel = args->GetPosition(panel);
        }
        record.inRoot = args->GetPosition(nullptr);
    }

    ::Windows::Foundation::Point Offset(::Windows::Foundation::Point point, float dx, float dy)
    {
        return ::Windows::Foundation::Point(point.X + dx, point.Y + dy);
    }

    void VerifyPointNear(::Windows::Foundation::Point expected, ::Windows::Foundation::Point actual, const wchar_t* what)
    {
        LOG_OUTPUT(L"%s: expected (%.2f, %.2f), actual (%.2f, %.2f)", what, expected.X, expected.Y, actual.X, actual.Y);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(expected.X - actual.X), 0.5f, what);
        VERIFY_IS_LESS_THAN_OR_EQUAL(std::abs(expected.Y - actual.Y), 0.5f, what);
    }

    void VerifyRightTapped(
        const RightTappedRecord& record,
        int expectedCount,
        IUnknown* expectedSource,
        ::Windows::Foundation::Point expectedInSender,
        ::Windows::Foundation::Point expectedInPanel,
        ::Windows::Foundation::Point expectedInRoot)
    {
        VERIFY_ARE_EQUAL(expectedCount, record.count);
        VERIFY_ARE_EQUAL(expectedSource, record.originalSource, L"The focused element (or the content root) should be the OriginalSource.");
        VERIFY_ARE_EQUAL(Microsoft::UI::Input::PointerDeviceType::Mouse, record.deviceType, L"A context-menu RightTapped reports a mouse.");
        VerifyPointNear(expectedInSender, record.inSender, L"Position relative to the handler's element");
        VerifyPointNear(expectedInPanel, record.inPanel, L"Position relative to the panel");
        VerifyPointNear(expectedInRoot, record.inRoot, L"Position relative to the root (null)");
    }

    // Injects WM_CONTEXTMENU as sent for the keyboard (lParam -1) and returns whether Xaml handled it. The message is
    // handled when the raised RightTapped ends up handled; the content root's own RightTapped listener marks every
    // unhandled mouse RightTapped handled, so the message is handled whether or not an app handler handles it.
    bool InjectContextMenu(xaml::UIElement^ element)
    {
        bool hasHooks = false;
        bool hasXamlRoot = false;
        bool handled = false;
        RunOnUIThread([&]()
        {
            auto hooks = HostingCoverageXamlTestHooks::GetForCurrentThread();
            auto xamlRoot = GetAbiXamlRoot(element);
            hasHooks = (hooks.Get() != nullptr);
            hasXamlRoot = (xamlRoot.Get() != nullptr);
            if (hasHooks && hasXamlRoot)
            {
                handled = InjectAndLog(hooks.Get(), xamlRoot.Get(), WM_CONTEXTMENU, 0, 0xFFFFFFFF, L"WM_CONTEXTMENU");
            }
        });
        VERIFY_IS_TRUE(hasHooks, L"IXamlTestHooks should be available on the UI thread.");
        VERIFY_IS_TRUE(hasXamlRoot, L"The element should have a XamlRoot.");
        return handled;
    }

    ::Windows::Foundation::Point GetRootOrigin(xaml::UIElement^ element)
    {
        return element->TransformToVisual(nullptr)->TransformPoint(::Windows::Foundation::Point(0, 0));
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

void JupiterControlInjectedMessageTests::InjectedContextMenuRaisesRightTappedAtFocusedElement()
{
    TestCleanupWrapper cleanup;

    // Non-square target at an asymmetric offset, so a swapped or untransformed center is detected.
    const float buttonLeft = 32.0f;
    const float buttonTop = 48.0f;
    const float textBlockLeft = 32.0f;
    const float textBlockTop = 120.0f;
    const ::Windows::Foundation::Point buttonCenter(60.0f, 20.0f);

    auto log = std::make_shared<ContextMenuLog>();
    xaml_controls::Grid^ panel = nullptr;
    xaml_controls::Button^ button = nullptr;
    xaml_controls::TextBlock^ textBlock = nullptr;
    xaml_docs::Hyperlink^ hyperlink = nullptr;
    ::Windows::Foundation::Point panelOrigin{};
    IUnknown* buttonIdentity = nullptr;
    IUnknown* hyperlinkIdentity = nullptr;

    auto buttonRightTappedRegistration = CreateSafeEventRegistration(xaml_controls::Button, RightTapped);
    auto textBlockRightTappedRegistration = CreateSafeEventRegistration(xaml_controls::TextBlock, RightTapped);
    auto panelRightTappedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, RightTapped);
    auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);

    RunOnUIThread([&]()
    {
        auto root = ref new xaml_controls::Grid();
        panel = ref new xaml_controls::Grid();
        panel->Margin = xaml::ThicknessHelper::FromLengths(24, 16, 0, 0);
        panel->Width = 300;
        panel->Height = 200;
        panel->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        panel->VerticalAlignment = xaml::VerticalAlignment::Top;

        button = ref new xaml_controls::Button();
        button->Content = L"Context target";
        button->Width = 120;
        button->Height = 40;
        button->Margin = xaml::ThicknessHelper::FromLengths(buttonLeft, buttonTop, 0, 0);
        button->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        button->VerticalAlignment = xaml::VerticalAlignment::Top;

        textBlock = ref new xaml_controls::TextBlock();
        textBlock->Margin = xaml::ThicknessHelper::FromLengths(textBlockLeft, textBlockTop, 0, 0);
        textBlock->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        textBlock->VerticalAlignment = xaml::VerticalAlignment::Top;
        hyperlink = ref new xaml_docs::Hyperlink();
        auto run = ref new xaml_docs::Run();
        run->Text = L"Context link";
        hyperlink->Inlines->Append(run);
        textBlock->Inlines->Append(hyperlink);

        panel->Children->Append(button);
        panel->Children->Append(textBlock);
        root->Children->Append(panel);
        TestServices::WindowHelper->WindowContent = root;

        Platform::WeakReference weakPanel(panel);
        buttonRightTappedRegistration.Attach(button, ref new xaml_input::RightTappedEventHandler([log, weakPanel](Platform::Object^ sender, xaml_input::RightTappedRoutedEventArgs^ args)
        {
            RecordRightTapped(log->target, sender, weakPanel, args);
            args->Handled = log->markTargetHandled;
        }));
        textBlockRightTappedRegistration.Attach(textBlock, ref new xaml_input::RightTappedEventHandler([log, weakPanel](Platform::Object^ sender, xaml_input::RightTappedRoutedEventArgs^ args)
        {
            RecordRightTapped(log->textBlock, sender, weakPanel, args);
        }));
        panelRightTappedRegistration.Attach(panel, ref new xaml_input::RightTappedEventHandler([log, weakPanel](Platform::Object^ sender, xaml_input::RightTappedRoutedEventArgs^ args)
        {
            RecordRightTapped(log->panel, sender, weakPanel, args);
        }));
        clickRegistration.Attach(button, [log]() { ++log->clickCount; });
    });
    TestServices::WindowHelper->WaitForIdle();

    FocusTestHelper::EnsureFocus(button, xaml::FocusState::Keyboard);
    TestServices::WindowHelper->WaitForIdle();

    double buttonWidth = 0.0;
    double buttonHeight = 0.0;
    IUnknown* focusedBeforeInjection = nullptr;
    RunOnUIThread([&]()
    {
        buttonWidth = button->ActualWidth;
        buttonHeight = button->ActualHeight;
        buttonIdentity = IdentityOf(button);
        hyperlinkIdentity = IdentityOf(hyperlink);
        focusedBeforeInjection = IdentityOf(xaml_input::FocusManager::GetFocusedElement(button->XamlRoot));
        panelOrigin = GetRootOrigin(panel);
    });
    LOG_OUTPUT(L"Panel origin in the root: (%.2f, %.2f)", panelOrigin.X, panelOrigin.Y);
    VERIFY_ARE_EQUAL(120.0, buttonWidth);
    VERIFY_ARE_EQUAL(40.0, buttonHeight);
    VERIFY_ARE_EQUAL(buttonIdentity, focusedBeforeInjection);

    const auto buttonCenterInPanel = Offset(buttonCenter, buttonLeft, buttonTop);
    const auto buttonCenterInRoot = Offset(panelOrigin, buttonCenterInPanel.X, buttonCenterInPanel.Y);

    LOG_OUTPUT(L"Not handled by the app: RightTapped is raised on the focused Button at its center and bubbles to the content root, which handles it.");
    VERIFY_IS_TRUE(InjectContextMenu(button));
    VerifyRightTapped(log->target, 1, buttonIdentity, buttonCenter, buttonCenterInPanel, buttonCenterInRoot);
    VerifyRightTapped(log->panel, 1, buttonIdentity, buttonCenterInPanel, buttonCenterInPanel, buttonCenterInRoot);
    VERIFY_ARE_EQUAL(0, log->textBlock.count);

    LOG_OUTPUT(L"Handled by the app: the Button's handler handles RightTapped, so the message is handled and the panel is not reached.");
    log->markTargetHandled = true;
    VERIFY_IS_TRUE(InjectContextMenu(button));
    VerifyRightTapped(log->target, 2, buttonIdentity, buttonCenter, buttonCenterInPanel, buttonCenterInRoot);
    VERIFY_ARE_EQUAL(1, log->panel.count, L"A handled RightTapped should not reach the panel's handler.");
    VERIFY_ARE_EQUAL(0, log->textBlock.count);

    LOG_OUTPUT(L"Focused Hyperlink: it is the source, the point is the root origin, and the TextBlock receives the bubbling event.");
    FocusTestHelper::EnsureFocus(hyperlink, xaml::FocusState::Keyboard);
    TestServices::WindowHelper->WaitForIdle();

    const ::Windows::Foundation::Point rootOrigin(0.0f, 0.0f);
    const auto rootOriginInPanel = ::Windows::Foundation::Point(-panelOrigin.X, -panelOrigin.Y);
    const auto rootOriginInTextBlock = Offset(rootOriginInPanel, -textBlockLeft, -textBlockTop);
    VERIFY_IS_TRUE(InjectContextMenu(button));
    VerifyRightTapped(log->textBlock, 1, hyperlinkIdentity, rootOriginInTextBlock, rootOriginInPanel, rootOrigin);
    VerifyRightTapped(log->panel, 2, hyperlinkIdentity, rootOriginInPanel, rootOriginInPanel, rootOrigin);
    VERIFY_ARE_EQUAL(2, log->target.count, L"The Button is not on the Hyperlink's route.");
    VERIFY_ARE_EQUAL(0, log->clickCount, L"A context-menu RightTapped must not click the Button.");

    IUnknown* focusedAfterInjection = nullptr;
    RunOnUIThread([&]()
    {
        focusedAfterInjection = IdentityOf(xaml_input::FocusManager::GetFocusedElement(button->XamlRoot));
    });
    VERIFY_ARE_EQUAL(hyperlinkIdentity, focusedAfterInjection, L"Focus should stay on the Hyperlink.");
}

void JupiterControlInjectedMessageTests::InjectedContextMenuWithoutFocusTargetsPublicRoot()
{
    TestCleanupWrapper cleanup;

    auto log = std::make_shared<ContextMenuLog>();
    xaml_controls::Grid^ root = nullptr;
    ::Windows::Foundation::Point rootOrigin{};
    IUnknown* rootIdentity = nullptr;
    bool hasFocusedElement = true;

    auto rootRightTappedRegistration = CreateSafeEventRegistration(xaml_controls::Grid, RightTapped);

    RunOnUIThread([&]()
    {
        // Nothing in this content can take focus.
        root = ref new xaml_controls::Grid();
        root->Width = 300;
        root->Height = 200;
        root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        root->VerticalAlignment = xaml::VerticalAlignment::Top;
        auto textBlock = ref new xaml_controls::TextBlock();
        textBlock->Text = L"Nothing focusable";
        root->Children->Append(textBlock);
        TestServices::WindowHelper->WindowContent = root;

        Platform::WeakReference weakRoot(root);
        rootRightTappedRegistration.Attach(root, ref new xaml_input::RightTappedEventHandler([log, weakRoot](Platform::Object^ sender, xaml_input::RightTappedRoutedEventArgs^ args)
        {
            RecordRightTapped(log->panel, sender, weakRoot, args);
        }));
    });
    TestServices::WindowHelper->WaitForIdle();

    double rootWidth = 0.0;
    double rootHeight = 0.0;
    RunOnUIThread([&]()
    {
        hasFocusedElement = xaml_input::FocusManager::GetFocusedElement(root->XamlRoot) != nullptr;
        rootOrigin = GetRootOrigin(root);
        rootIdentity = IdentityOf(root);
        rootWidth = root->ActualWidth;
        rootHeight = root->ActualHeight;
    });
    VERIFY_IS_FALSE(hasFocusedElement, L"Nothing in this content can take focus.");
    VERIFY_ARE_EQUAL(300.0, rootWidth);
    VERIFY_ARE_EQUAL(200.0, rootHeight);

    const ::Windows::Foundation::Point rootCenter(150.0f, 100.0f);
    VERIFY_IS_TRUE(InjectContextMenu(root));
    VerifyRightTapped(log->panel, 1, rootIdentity, rootCenter, rootCenter, Offset(rootOrigin, rootCenter.X, rootCenter.Y));
}

namespace
{
    xaml_primitives::Popup^ FindPopupInTemplate(xaml::DependencyObject^ element)
    {
        const int count = xaml_media::VisualTreeHelper::GetChildrenCount(element);
        for (int i = 0; i < count; ++i)
        {
            auto child = xaml_media::VisualTreeHelper::GetChild(element, i);
            if (auto popup = dynamic_cast<xaml_primitives::Popup^>(child))
            {
                return popup;
            }
            if (auto popup = FindPopupInTemplate(child))
            {
                return popup;
            }
        }
        return nullptr;
    }

    // Right-button press and release on the center of an element; the button is released even if the press fails part-way.
    void RightClick(xaml::FrameworkElement^ element)
    {
        bool released = false;
        auto releaseButton = wil::scope_exit([&]()
        {
            if (!released)
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(element, 0, 0, MouseButton::Right);
                }
                catch (...)
                {
                    LOG_OUTPUT(L"Releasing the right mouse button failed.");
                }
            }
        });
        TestServices::InputHelper->MouseButtonDown(element, 0, 0, MouseButton::Right);
        TestServices::InputHelper->MouseButtonUp(element, 0, 0, MouseButton::Right);
        released = true;
    }
}

void JupiterControlInjectedMessageTests::RightPressOutsideLightDismissEditableComboBoxClosesDropDown()
{
    TestCleanupWrapper cleanup;

    struct ComboBoxLog
    {
        unsigned int dropDownOpenedCount = 0;
        unsigned int dropDownClosedCount = 0;
        unsigned int targetRightPressCount = 0;
        std::shared_ptr<Event> dropDownOpened = std::make_shared<Event>();
        std::shared_ptr<Event> dropDownClosed = std::make_shared<Event>();
        std::shared_ptr<Event> targetRightPressed = std::make_shared<Event>();
    };

    auto log = std::make_shared<ComboBoxLog>();
    xaml_controls::ComboBox^ comboBox = nullptr;
    xaml_controls::Border^ target = nullptr;
    xaml_primitives::Popup^ dropDownPopup = nullptr;
    xaml::UIElement^ outsidePressCatcher = nullptr;

    auto openedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownOpened);
    auto closedRegistration = CreateSafeEventRegistration(xaml_controls::ComboBox, DropDownClosed);
    auto targetPressedRegistration = CreateSafeEventRegistrationForHandledEvents(xaml::UIElement, PointerPressedEvent);

    auto restoreState = wil::scope_exit([&]()
    {
        try
        {
            if (targetPressedRegistration.IsAttached()) { targetPressedRegistration.Detach(); }
            if (closedRegistration.IsAttached()) { closedRegistration.Detach(); }
            if (openedRegistration.IsAttached()) { openedRegistration.Detach(); }
        }
        catch (...)
        {
            LOG_OUTPUT(L"Detaching the ComboBox handlers failed.");
        }

        RunCleanupStepOnUIThread([&]()
        {
            if (comboBox)
            {
                comboBox->IsDropDownOpen = false;
            }
        });
        RunCleanupStepOnUIThread([&]()
        {
            if (outsidePressCatcher)
            {
                outsidePressCatcher->IsHitTestVisible = true;
            }
            if (dropDownPopup)
            {
                dropDownPopup->IsLightDismissEnabled = false;
            }
        });
    });

    RunOnUIThread([&]()
    {
        auto root = ref new xaml_controls::Grid();

        comboBox = ref new xaml_controls::ComboBox();
        comboBox->IsEditable = true;
        comboBox->Width = 200;
        comboBox->HorizontalAlignment = xaml::HorizontalAlignment::Left;
        comboBox->VerticalAlignment = xaml::VerticalAlignment::Top;
        comboBox->Margin = xaml::ThicknessHelper::FromUniformLength(20);
        comboBox->Items->Append(ref new Platform::String(L"One"));
        comboBox->Items->Append(ref new Platform::String(L"Two"));
        comboBox->Items->Append(ref new Platform::String(L"Three"));
        root->Children->Append(comboBox);

        // Bottom-right, away from the drop-down that opens below the ComboBox.
        target = ref new xaml_controls::Border();
        target->Width = 120;
        target->Height = 60;
        target->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Red);
        target->HorizontalAlignment = xaml::HorizontalAlignment::Right;
        target->VerticalAlignment = xaml::VerticalAlignment::Bottom;
        target->Margin = xaml::ThicknessHelper::FromUniformLength(20);
        root->Children->Append(target);

        TestServices::WindowHelper->WindowContent = root;
    });
    TestServices::WindowHelper->WaitForIdle();

    bool popupWasLightDismiss = true;
    RunOnUIThread([&]()
    {
        dropDownPopup = FindPopupInTemplate(comboBox);
        if (dropDownPopup)
        {
            popupWasLightDismiss = dropDownPopup->IsLightDismissEnabled;
        }
    });
    VERIFY_IS_NOT_NULL(dropDownPopup);
    VERIFY_IS_FALSE(popupWasLightDismiss, L"The stock template's Popup is not light-dismiss: ComboBox dismisses its drop-down itself.");

    openedRegistration.Attach(comboBox, [log]() { ++log->dropDownOpenedCount; log->dropDownOpened->Set(); });
    closedRegistration.Attach(comboBox, [log]() { ++log->dropDownClosedCount; log->dropDownClosed->Set(); });
    targetPressedRegistration.Attach(target, ref new xaml_input::PointerEventHandler([log](Platform::Object^ sender, xaml_input::PointerRoutedEventArgs^ args)
    {
        if (args->GetCurrentPoint(dynamic_cast<xaml::UIElement^>(sender))->Properties->IsRightButtonPressed)
        {
            ++log->targetRightPressCount;
            log->targetRightPressed->Set();
        }
    }));

    auto openDropDown = [&]()
    {
        log->dropDownOpened->Reset();
        RunOnUIThread([&]() { comboBox->IsDropDownOpen = true; });
        log->dropDownOpened->WaitForDefault();
        TestServices::WindowHelper->WaitForIdle();
    };

    LOG_OUTPUT(L"Control: stock template, right press on the element outside the open drop-down.");
    openDropDown();
    RightClick(target);
    const bool controlPressReached = log->targetRightPressed->WaitForNoThrow(log->targetRightPressed->Timeout);
    TestServices::WindowHelper->WaitForIdle();
    ComboBoxLog controlSnapshot;
    bool isDropDownOpen = false;
    RunOnUIThread([&]()
    {
        controlSnapshot = *log;
        isDropDownOpen = comboBox->IsDropDownOpen;
    });
    LOG_OUTPUT(L"Control: target right presses %u, drop-down closed count %u, open %d.", controlSnapshot.targetRightPressCount, controlSnapshot.dropDownClosedCount, isDropDownOpen);
    VERIFY_IS_TRUE(controlPressReached, L"The right press passes through to the element outside the drop-down.");
    VERIFY_ARE_EQUAL(1u, controlSnapshot.targetRightPressCount);
    VERIFY_ARE_EQUAL(0u, controlSnapshot.dropDownClosedCount);
    VERIFY_IS_TRUE(isDropDownOpen, L"With the stock template the right press does not close the drop-down.");

    log->dropDownClosed->Reset();
    RunOnUIThread([&]() { comboBox->IsDropDownOpen = false; });
    log->dropDownClosed->WaitForDefault();
    TestServices::WindowHelper->WaitForIdle();

    LOG_OUTPUT(L"Template-modified: the drop-down Popup is light-dismiss and the ComboBox's outside-press catcher is not hit-testable.");
    RunOnUIThread([&]() { dropDownPopup->IsLightDismissEnabled = true; });
    openDropDown();

    unsigned int popupChildCount = 0;
    xaml::UIElement^ catcherCandidate = nullptr;
    bool candidateIsCanvas = false;
    unsigned int candidateChildCount = 0;
    double candidateWidth = 0.0;
    double candidateHeight = 0.0;
    ::Windows::Foundation::Size rootSize{};
    RunOnUIThread([&]()
    {
        // The ComboBox puts its full-size outside-press catcher first in the Panel it makes the Popup's child.
        if (auto popupChild = dynamic_cast<xaml_controls::Panel^>(dropDownPopup->Child))
        {
            popupChildCount = popupChild->Children->Size;
            if (popupChildCount > 1)
            {
                catcherCandidate = popupChild->Children->GetAt(0);
                if (auto canvas = dynamic_cast<xaml_controls::Canvas^>(catcherCandidate))
                {
                    candidateIsCanvas = true;
                    candidateChildCount = canvas->Children->Size;
                    candidateWidth = canvas->Width;
                    candidateHeight = canvas->Height;
                }
            }
        }
        rootSize = comboBox->XamlRoot->Size;
    });
    LOG_OUTPUT(L"Popup child count %u; first child: Canvas %d with %u children, %.1fx%.1f; XamlRoot %.1fx%.1f.",
        popupChildCount, candidateIsCanvas, candidateChildCount, candidateWidth, candidateHeight, rootSize.Width, rootSize.Height);
    VERIFY_IS_GREATER_THAN(popupChildCount, 1u);
    VERIFY_IS_TRUE(candidateIsCanvas, L"The first child of the drop-down Popup's child is the ComboBox's light-dismiss Canvas.");
    VERIFY_ARE_EQUAL(0u, candidateChildCount, L"The light-dismiss Canvas does not hold the drop-down content.");
    VERIFY_IS_GREATER_THAN_OR_EQUAL(candidateWidth, static_cast<double>(rootSize.Width), L"The light-dismiss Canvas covers the XamlRoot.");
    VERIFY_IS_GREATER_THAN_OR_EQUAL(candidateHeight, static_cast<double>(rootSize.Height), L"The light-dismiss Canvas covers the XamlRoot.");
    RunOnUIThread([&]()
    {
        outsidePressCatcher = catcherCandidate;
        outsidePressCatcher->IsHitTestVisible = false;
    });
    TestServices::WindowHelper->WaitForIdle();

    log->targetRightPressed->Reset();
    log->dropDownClosed->Reset();
    RightClick(target);
    const bool pressReached = log->targetRightPressed->WaitForNoThrow(log->targetRightPressed->Timeout);
    const bool dropDownClosed = log->dropDownClosed->WaitForNoThrow(log->dropDownClosed->Timeout);
    TestServices::WindowHelper->WaitForIdle();

    ComboBoxLog snapshot;
    bool popupOpen = true;
    RunOnUIThread([&]()
    {
        snapshot = *log;
        isDropDownOpen = comboBox->IsDropDownOpen;
        popupOpen = dropDownPopup->IsOpen;
    });
    LOG_OUTPUT(L"Template-modified: target right presses %u, DropDownClosed raised by the press %d, drop-down open %d, popup open %d.",
        snapshot.targetRightPressCount, dropDownClosed, isDropDownOpen, popupOpen);
    VERIFY_IS_TRUE(pressReached, L"The right press still passes through to the element outside the drop-down.");
    VERIFY_ARE_EQUAL(2u, snapshot.targetRightPressCount);
    VERIFY_IS_TRUE(dropDownClosed, L"The right press outside the light-dismiss Popup closes it.");
    VERIFY_ARE_EQUAL(2u, snapshot.dropDownClosedCount, L"One programmatic close after the control, one light-dismiss close.");
    VERIFY_ARE_EQUAL(2u, snapshot.dropDownOpenedCount);
    VERIFY_IS_FALSE(isDropDownOpen);
    VERIFY_IS_FALSE(popupOpen);
}

}
