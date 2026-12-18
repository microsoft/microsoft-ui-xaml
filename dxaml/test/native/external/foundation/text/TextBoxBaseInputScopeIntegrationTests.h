// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Text {

    class TextBoxBaseInputScopeIntegrationTests : public WEX::TestClass<TextBoxBaseInputScopeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxBaseInputScopeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyEveryInputScopeNameValueIsForwardedToRichEdit)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that each of the 43 InputScopeNameValue names, assigned as a one-name InputScope on a TextBox, is reported as forwarded to RichEdit with its Win32 IS_* value (SendInputScopeToRichEditInfo ETW event).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPersonalFullNameScopeDisablesDefaultSpellCheck)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that a PersonalFullName InputScope (first name only) turns the default IsSpellCheckEnabled off for TextBox and RichEditBox when the template is applied, while explicit values and other scopes keep spell checking on.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidMaxLengthAndWrapWholeWordsAreRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that TextBox rejects MaxLength -1 and TextWrapping WrapWholeWords and RichEditBox rejects MaxLength -1 with E_INVALIDARG, RichEditBox with the same error message as TextBox, leaving the previous values unchanged, while 0 and NoWrap are accepted.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOutOfRangeEnumValuesAreRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that assigning an InputScope whose name value is undefined fails with E_FAIL, an undefined CharacterCasing fails with E_INVALIDARG, and the TextBox still forwards a valid InputScope and accepts a valid CharacterCasing afterwards.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBoxedResourceValuesAreValidated)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies on both parser routes that boxed x:Int32 and TextWrapping StaticResources set valid MaxLength/TextWrapping on TextBox and RichEditBox, and that a negative MaxLength or WrapWholeWords resource fails the load with E_XAMLPARSEFAILED although the same resources load on Button.TabIndex and TextBlock.TextWrapping.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
