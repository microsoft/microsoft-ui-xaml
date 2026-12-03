// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class InputValidationCommandParentIntegrationTests : public WEX::TestClass<InputValidationCommandParentIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(InputValidationCommandParentIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(AttachedCommandModeAndKindResolveTextBoxValidationStates)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the InputValidationKind/Mode of an InputValidationCommand shared by two TextBoxes can change, and that each TextBox's InputValidationEnabledStates is resolved from the command's current mode/kind and its own settings when its own validation settings change, while a TextBox without the command uses only its own settings.")
        END_TEST_METHOD()
    };

} } } } } }