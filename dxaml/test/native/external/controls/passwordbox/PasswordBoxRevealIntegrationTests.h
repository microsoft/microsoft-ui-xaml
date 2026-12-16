// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace PasswordBox {

    class PasswordBoxRevealIntegrationTests : public WEX::TestClass<PasswordBoxRevealIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PasswordBoxRevealIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyRevealButtonPressAndToggleTransitions)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies the default ToggleButton reveal part: UIA Toggle on/off reveals and hides the password (UIA text) with one Checked/Unchecked each; holding the mouse on the checked button keeps the password shown and releasing unchecks it (one Unchecked) and hides it; after retyping, holding the unchecked button shows the password while it stays unchecked, and releasing hides it, raises one Checked and leaves it unchecked; Password is unchanged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCheckBoxRevealPartTogglesPasswordAndFocus)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies a CheckBox reveal part: without app content it gets a non-empty localized content and app content is kept; from unchecked, clicking it raises Checked, focuses the PasswordBox with FocusState Pointer and reveals the password; clicking again raises Unchecked, keeps that focus and hides the password; checking it with the Space key raises Checked, focuses the PasswordBox with FocusState Pointer, reveals the password and leaves Password unchanged; the other PasswordBox stays unchecked and hidden.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
