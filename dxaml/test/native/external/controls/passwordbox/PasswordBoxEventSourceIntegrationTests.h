// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace PasswordBox {

    class PasswordBoxEventSourceIntegrationTests : public WEX::TestClass<PasswordBoxEventSourceIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PasswordBoxEventSourceIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyMouseDoubleClickRaisesDoubleTapped)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a mouse double-click inside a PasswordBox raises DoubleTapped once with PointerDeviceType Mouse from inside the PasswordBox, already handled by the text engine, that the password text under the pointer is selected (UIA selection) and that Password is unchanged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInputValidationPropertiesAndCommandOnPasswordChange)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies PasswordBox input validation with a template declaring the validation parts: default Kind/Mode Auto, null ErrorTemplate, no errors; a required ValidationContext shows the required-header part (not shown without a context); Kind and Mode select the Compact/Inline/Disabled validation visual state; ErrorTemplate round-trips; password changes ask the ValidationCommand (CanValidate, then Validate only when approved) and stop reaching it after it is cleared; no validation error appears.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyValidationEventSubscriptionsSurvivePasswordChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies PasswordBox validation events: Password edits raise no ValidationError; adding an InputValidationError sets HasValidationErrors and raises ValidationError(Added, that error) once on each subscribed handler with the PasswordBox as sender; removing it raises ValidationError(Removed) only on handlers still subscribed; with every handler removed no handler runs, and handlers subscribed again receive the next change; HasValidationErrorsChanged handlers can be added (distinct non-zero tokens), removed without error and added again after every handler was removed.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCopyAndCutKeysDoNotExposePassword)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that Ctrl+C and Ctrl+X on a focused PasswordBox with its whole password selected neither copy the password to the clipboard (a following Ctrl+V in a TextBox pastes the text copied before) nor remove it from the PasswordBox.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyImplicitStyleSetsPasswordOfParsedPasswordBox)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that an implicit Style with a Password setter, defined in the resources of a XamlReader-loaded panel, sets the Password of a PasswordBox declared in that markup once the panel is shown, and that a PasswordBox with a local Password keeps it.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
