// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Styles {

    class SetterSealingIntegrationTests : public WEX::TestClass<SetterSealingIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(SetterSealingIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(SetterMutationRulesAreEnforced)
            TEST_METHOD_PROPERTY(L"Description", L"A Setter added to a Style's Setters is sealed: changing its Value, Property or Target fails with E_ACCESSDENIED and leaves the setter and the style's effect unchanged (while an unsealed setter can still be changed). A Setter with both Property and Target set is ambiguous: reading its Value fails and it cannot be added to a SetterBaseCollection, both with E_NER_INVALID_OPERATION (0x800F1000) and the same diagnosis.")
        END_TEST_METHOD()
    };

} } } } } }
