// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Button {

class ButtonIntegrationTests : public WEX::TestClass<ButtonIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(ButtonIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"ab3da967-c6a7-4e5b-b3c4-c53c6c46175c;a69ddfa4-5142-4bed-887d-6d0ca14a3473")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(CanInstantiate)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully create a Button.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanEnterAndLeaveLiveTree)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully add/remove a Button from the live tree.")
        TEST_METHOD_PROPERTY(L"BVT", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanClickUsingTap)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that the click event is fired when the button is tapped.")
        TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanFireRightTappedEventUsingHold)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that the RightTapped event is fired when the button is held.")
        TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanRecoverKeyboardInvocationAfterPointerCancellation)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that a button can still be invoked by keyboard after its parent is collapsed while the pointer is pressed.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateUIElementTree)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the UI element tree of Button in various visual states.")
        TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
        TEST_METHOD_PROPERTY(L"Ignore", L"True") //Unreliable test: ButtonIntegrationTests::ValidateUIElementTree
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateFootprint)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the ActualWidth and ActualHeight of Button.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanActivateWithClickModeHover)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that we can activate a Button set to ClickMode::Hover by hovering a pointer over it.")
        TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanExecuteICommands)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that we can use CommandParameters and execute ICommands with a click.")
        TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanDetectChangesToCanExecuteWithoutBeingInVisualTree)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that we properly pick up changes to a command's CanExecute property that occur when we're out of the visual tree once we're back in the visual tree.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyStatesForMouseInteraction)
        TEST_METHOD_PROPERTY(L"Description", L"Verifies the VSM state and FocusState/IsPointerOver/IsPressed properties when Button is used with mouse")
        TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        TEST_METHOD_PROPERTY(L"TestPass:MaxOSVer", WINDOWS_OS_VERSION_22H2) // This test is currently failing on 23h2.
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanInheritFromButtonWithoutImplementingIWeakReferenceSource)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that we can inherit from Button/ButtonBase in WRL with a class that doesn't implement IWeakReferenceSource.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateAccentButtonUIElementTree)
        TEST_METHOD_PROPERTY(L"Description", L"Validates a button with the AccentButtonStyle style applied.")
        TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateSettingUICommandSetsProperties)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that setting the Command property to a UICommand causes the Button to properly pick up the properties from the object.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateSettingUICommandDoesNotOverwriteProperties)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that setting the Command property to a UICommand does not cause a Button to overwrite an already-set value of the properties.")
    END_TEST_METHOD()

#ifdef MUX_PRERELEASE
    BEGIN_TEST_METHOD(CanInvokeDefaultButtonWithEnter)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that pressing Enter invokes a Button with IsDefault=true when unhandled by the focused control.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanInvokeCancelButtonWithEscape)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that pressing Escape invokes a Button with IsCancel=true when unhandled by the focused control.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(IsDefaultedTracksFocusAndAcceptsReturn)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that Button.IsDefaulted tracks focus, AcceptsReturn controls, CheckBox, another Button, and IsDefault changes.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(DisabledCollapsedDetachedButtonsAreNotInvoked)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that disabled, collapsed, or detached IsDefault/IsCancel buttons are not invoked and have IsDefaulted=false.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(MultipleDefaultAndCancelButtonsAreDeterministic)
        TEST_METHOD_PROPERTY(L"Description", L"Validates deterministic selection among multiple IsDefault/IsCancel buttons in the same scope.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(NestedPopupScopeIsolatesAndRestoresDefaultAndCancel)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that an open Popup isolates its own IsDefault/IsCancel scope and restores the background scope when closed.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ModifierKeysDoNotInvokeDefaultButton)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that Ctrl+Enter does not invoke a default Button.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(HyperlinkPriorityAndPopupScopeIsolation)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that focused Hyperlink keeps Enter priority and resolves its containing popup scope for Escape.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(LightDismissPopupAndFocusClearIsolation)
        TEST_METHOD_PROPERTY(L"Description", L"Validates light-dismiss Popup self-focus isolation and clearing IsDefaulted when focus clears.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ReentrancyAndLifecycleEdgeCases)
        TEST_METHOD_PROPERTY(L"Description", L"Validates IsDefaulted callback reentrancy, styled LeaveImpl unregistration, and effective IsCancel re-reads.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(DefaultedVisualStateSurvivesPointerHover)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that Defaulted applies a distinct BorderBrush without resizing and survives PointerOver.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(GlobalAcceleratorsSuppressDefaultAndCancel)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that Enter and Escape KeyboardAccelerators do not also invoke default or cancel Buttons on KeyUp.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ScopeChangeBetweenKeyDownAndKeyUpDoesNotInvoke)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that changing popup scope between KeyDown and KeyUp does not invoke a button in the new scope.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(EnterConsumingControlsSuppressIsDefaulted)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that AutoSuggestBox, ComboBox, ListViewItem, NumberBox, SplitButton, and ContentDialog.DefaultButton suppress IsDefaulted.")
    END_TEST_METHOD()
#endif // MUX_PRERELEASE

private:
    Platform::String^ m_commandParameter = "buttonCommandParameter1";
};

} } } } } }

