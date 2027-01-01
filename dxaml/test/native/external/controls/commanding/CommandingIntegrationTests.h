// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

    class CommandingIntegrationTests : public WEX::TestClass<CommandingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CommandingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"d96ffe50-c538-42ef-918b-517ad455f1e0;65d77a94-832e-4d74-af02-4e3b3f5180cc;b34da8d2-333d-40a9-a19c-94b1f9785580")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateUICommandExecute)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ExecuteRequested is raised in response to a call to UICommand.Execute().")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateUICommandCanExecuteDefaultsToTrue)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ExecuteRequested.CanExecute() returns true by default if no CanExecuteRequested handler is provided.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateUICommandCanExecute)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that CanExecuteRequested is raised in response to a call to ExecuteRequested.CanExecute().")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UICommandCanUpdateCanExecute)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ExecuteRequested.NotifyCanExecuteChanged() raises CanExecuteChanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChildCommandIsDelegatedTo)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that having a child ICommand causes Execute and CanExecute to be delegated to it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateCommandLibraryProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the properties set by default by the command library UICommands are as expected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateCommandLibraryPropertiesNonEnglish)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the properties set by default by the command library UICommands are different when not on en-US.")
            TEST_METHOD_PROPERTY(L"Ignore", L"TRUE")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateCommandLibraryCanBeUsedInXaml)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that StandardUICommand.Kind is settable in XAML.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChangingStandardUICommandKindChangesProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that changing StandardUICommand.Kind causes the command's properties to change.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChangingStandardUICommandKindDoesNotOverrideDirectlySetProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that changing StandardUICommand.Kind does not change properties that have been directly set by an app author.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateStandardUICommandCedesAcceleratorOwnership)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that changing StandardUICommand.Kind replaces untouched keyboard accelerators with the new kind's, but leaves them alone (also on later Kind changes) once the app cleared them or added a second one (even when the app later leaves only an accelerator equal to the one the command had set), while the label still follows the kind.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateKeyboardAcceleratorsFromCommands)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that keyboard accelerators received from commands function when the accelerator keys are pressed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateSelectionFlyoutDismissalOnPointerMove)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that moving the mouse pointer away from a SelectionFlyout hides it.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop") // Mouse input helper doesn't work on phone/onecore
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"TestPass:MaxOSVer", WINDOWS_OS_VERSION_22H2) // This test is currently failing on 23h2.
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateSelectionFlyoutDoesNotDismissAfterExpand)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that moving the mouse pointer away from a SelectionFlyout does not hide it if it has been expanded once.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop") // Mouse input helper doesn't work on phone/onecore
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"TestPass:MaxOSVer", WINDOWS_OS_VERSION_22H2) // This test is currently failing on 23h2.
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateKeyboardingToOpenSubMenuGivesFocus)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that using the keyboard to navigate to an open sub-menu gives focus to that sub-menu.")
        END_TEST_METHOD()
        
        BEGIN_TEST_METHOD(ValidateNoLayoutCycleAt125PercentScale)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that CommandBarFlyout does not encounter a layout cycle at 125%.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateKeyboardAcceleratorsAddedAfterCommandAssignmentNotPropagated)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that keyboard accelerators added to a XamlUICommand after it has been assigned as a Button's Command are not propagated to the Button.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateLaterKeyboardAcceleratorsIgnored)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that if the app changes the XamlUICommand.KeyboardAccelerator object after the XamlUICommand has been bound, the target's KeyboardAccelerators are NOT updated.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateInitialAcceleratorPropagatedButLateAdditionNot)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a keyboard accelerator set on a XamlUICommand before assigning the command to a Button is propagated, but a later addition is not.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChildCommandCanExecuteChangedIsRelayed)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlUICommand raises CanExecuteChanged when its child Command raises CanExecuteChanged or when the child Command is replaced, and stops listening to a child Command once it is replaced.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChildCommandCanExecuteChangedOffThreadIsNotRelayed)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlUICommand does not raise CanExecuteChanged when its child Command raises CanExecuteChanged on a thread other than the UI thread, matching XamlUICommand.NotifyCanExecuteChanged().")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChildCommandSubscriptionFollowsReentrantCommandChange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when a TwoWay binding converter replaces XamlUICommand.Command while the first change is being processed, XamlUICommand ends up listening only to its current child Command.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateReleasedXamlUICommandUnsubscribesFromChildCommand)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that released XamlUICommands remove their CanExecuteChanged handlers from a child Command they share with a live XamlUICommand, and that a later raise with a null sender notifies only the live one.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChildCommandThatRejectsHandlerCanStillBeSet)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that setting XamlUICommand.Command to a command whose CanExecuteChanged add accessor throws still succeeds, as before the relay existed, and CanExecute still uses the child.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateChildCommandAddAccessorClearingCommand)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when the child Command's CanExecuteChanged add accessor clears XamlUICommand.Command, XamlUICommand does not stay subscribed to the child.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateSelfOrCyclicChildCommandDoesNotRelayRecursively)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a XamlUICommand whose child Command is itself, or two XamlUICommands that are each other's child Command, do not relay CanExecuteChanged recursively.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateAppBarButtonFollowsChildCommandCanExecuteChanged)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an AppBarButton whose Command is a XamlUICommand wrapping a child ICommand becomes enabled when the child command's CanExecute changes from false to true, including after the button is unloaded and reloaded (GitHub #8906).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateButtonFollowsChainedStandardUICommandChild)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a Button whose Command is a XamlUICommand wrapping a StandardUICommand wrapping an app ICommand follows the app command's CanExecuteChanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateStandardUICommandKeepsChildSubscriptionWhenKindChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that StandardUICommand relays its child Command's CanExecuteChanged and keeps listening to the child after Kind changes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateButtonFollowsChildChangeMadeByCanExecuteChangedListener)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when an app listener of XamlUICommand.CanExecuteChanged changes the child Command's CanExecute once or twice while the event is being raised, a Button that already handled the event ends up with the final enabled state.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateCommandReplacedFromChildRemoveAccessorOrListener)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that XamlUICommand listens only to its current child Command, and a Button follows it, when the old child's remove accessor or a CanExecuteChanged listener sets Command again.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ValidateNotifyCanExecuteChangedWorkaroundStillWorks)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an app that calls XamlUICommand.NotifyCanExecuteChanged from its child command's CanExecuteChanged handler (the workaround before the relay) still gets a correct Button state.")
        END_TEST_METHOD()

    private:
        void ValidateSelectionFlyoutDismissalOnPointerMove(bool shouldExpandBeforePointerMove);

        void ValidateCommandLibraryKind(
            xaml_input::StandardUICommandKind kind,
            Platform::String^ expectedLabel,
            xaml_controls::Symbol expectedSymbol,
            ::Windows::System::VirtualKey expectedAcceleratorKey,
            ::Windows::System::VirtualKeyModifiers expectedAcceleratorModifiers,
            Platform::String^ expectedDescription);

        void ValidateCommandLibraryKind(
            xaml_input::StandardUICommand^ command,
            Platform::String^ expectedLabel,
            xaml_controls::Symbol expectedSymbol,
            ::Windows::System::VirtualKey expectedAcceleratorKey,
            ::Windows::System::VirtualKeyModifiers expectedAcceleratorModifiers,
            Platform::String^ expectedDescription);

        void ValidateCommandLibraryKind(
            xaml_input::StandardUICommand^ command,
            Platform::String^ expectedLabel,
            xaml_controls::SymbolIconSource^ expectedSymbolIconSource,
            ::Windows::System::VirtualKey expectedAcceleratorKey,
            ::Windows::System::VirtualKeyModifiers expectedAcceleratorModifiers,
            Platform::String^ expectedDescription);

        void ValidateCommandLibraryKindPseudoLoc(
            xaml_input::StandardUICommandKind kind,
            Platform::String^ englishLabel,
            Platform::String^ englishDescription);
    };

} } } } } }