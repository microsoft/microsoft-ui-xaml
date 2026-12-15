// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ItemsControl {

    class StyleSelectorBaseIntegrationTests : public WEX::TestClass<StyleSelectorBaseIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(StyleSelectorBaseIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyBaseStyleSelectorSelectsNoStyle)
            TEST_METHOD_PROPERTY(L"Description", L"The base StyleSelector (and a subclass that does not override SelectStyleCore) selects no style and rejects a null container; as a ListView's ItemContainerStyleSelector it leaves containers without a local Style.")
        END_TEST_METHOD()
    };

} } } } } }