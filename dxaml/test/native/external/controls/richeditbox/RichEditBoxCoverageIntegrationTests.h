// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichEditBox {

    // RichEditBox linguistic alternatives (TextAlternativesOperation) and explicit-height resize while focused.
    class RichEditBoxCoverageIntegrationTests : public WEX::TestClass<RichEditBoxCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RichEditBoxCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyGetLinguisticAlternativesAsyncWithoutComposition)
            TEST_METHOD_PROPERTY(L"Description", L"Without an IME composition, RichEditBox.GetLinguisticAlternativesAsync returns an already completed operation with an empty result that honors the IAsyncOperation contract (unique ids, late Completed handler invoked once, single assignment, Cancel after completion, Close).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyExplicitHeightChangeWhileFocusedSkipsAnimation)
            TEST_METHOD_PROPERTY(L"Description", L"A focused RichEditBox resizes in one step: changing its explicit Height raises one SizeChanged from the old to the new height and keeps the local Height; with auto Height, no wrapping and no AcceptsReturn, shrinking to the content and growing with MinHeight each raise one SizeChanged and Height stays auto.")
        END_TEST_METHOD()
    };

}}}}}}
