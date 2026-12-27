// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class WinTextCoreNumberSubstitutionIntegrationTests : public WEX::TestClass<WinTextCoreNumberSubstitutionIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(WinTextCoreNumberSubstitutionIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyIntlSettingChangeKeepsNativeDigitLayout)
            TEST_METHOD_PROPERTY(L"Description", L"With bn-BD native digit substitution available (else Skipped), bn-BD ASCII digits lay out like literal Bengali digits and unlike en-US digits; a WM_SETTINGCHANGE 'intl' delivered to the XAML content's top-level window re-measures the visual tree while an unrelated setting name does not, and afterwards the bn-BD and en-US digits re-format with the same widths (bn-BD still native).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
