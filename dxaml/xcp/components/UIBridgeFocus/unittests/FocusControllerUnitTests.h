// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "WexTestClass.h"

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace UIBridgeFocus {
    class FocusControllerUnitTests
    {
    public:
        BEGIN_TEST_CLASS(FocusControllerUnitTests)
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_CLASS()

        BEGIN_TEST_METHOD(FocusRestoreReleasesActivationFactory)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies FocusController::FireGotFocus releases its owned XamlSourceFocusNavigationRequest activation factory.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FocusRestoreHandlesNullActivationFactory)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies FocusController::FireGotFocus returns E_POINTER cleanly when activation factory creation returns null.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FireGotFocusReusesExplicitRequestWithoutCreatingFactory)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies FocusController::FireGotFocus reuses an explicit request without allocating an activation factory.")
        END_TEST_METHOD()
    };

} } } } }
