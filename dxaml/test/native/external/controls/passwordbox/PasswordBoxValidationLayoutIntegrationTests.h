// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace PasswordBox {

    class PasswordBoxValidationLayoutIntegrationTests : public WEX::TestClass<PasswordBoxValidationLayoutIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PasswordBoxValidationLayoutIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyNegativeMaxLengthAndStringResourcePasswordCharValidation)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that PasswordBox.MaxLength = -1 throws E_INVALIDARG and keeps the previous value while 0 is accepted, and that on both XAML parser routes a one-character x:String resource sets PasswordChar while two-character and empty x:String resources make the load fail with E_XAMLPARSEFAILED, although the same resources load as TextBlock.Text.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRevealButtonFollowsFiveEmWidthThreshold)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that the reveal button of a focused Peek PasswordBox with a typed password is shown only while the arranged width exceeds five times the font size: at FontSize 20 it is collapsed at width 100 and shown at 101 (in both directions), at FontSize 30 it is collapsed at 150 and shown at 151, while the arranged width equals Width and the password and the Keyboard focus state are kept.")
        END_TEST_METHOD()
    };

} } } } } }
