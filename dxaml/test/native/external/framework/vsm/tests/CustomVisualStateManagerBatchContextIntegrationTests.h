// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

    class CustomVisualStateManagerBatchContextIntegrationTests :
        public WEX::TestClass<CustomVisualStateManagerBatchContextIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CustomVisualStateManagerBatchContextIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(BaseVisualStateManagerActivationReturnsExpectedInterface)
            TEST_METHOD_PROPERTY(L"Description", L"The public VisualStateManager constructor creates an object of runtime class Microsoft.UI.Xaml.VisualStateManager.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ListViewItemStateChangeUsesCustomManager)
            TEST_METHOD_PROPERTY(L"Description", L"A selected ListViewItem applies its public Selected visual state through the custom visual-state-manager override installed on its template root.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BaseVisualStateManagerAsCustomManagerAppliesStates)
            TEST_METHOD_PROPERTY(L"Description", L"A plain VisualStateManager instance installed as the custom manager on a template root is returned by GetCustomVisualStateManager and applies the states the control and the app request.")
        END_TEST_METHOD()
    };

} } } } }
