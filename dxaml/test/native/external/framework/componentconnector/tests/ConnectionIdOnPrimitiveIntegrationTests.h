// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

        // Covers x:ConnectionId on an x:String created from its initialization text: the component's
        // IComponentConnector.Connect receives the string value, alongside ordinary element connections.
        class ConnectionIdOnPrimitiveIntegrationTests : public WEX::TestClass<ConnectionIdOnPrimitiveIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ConnectionIdOnPrimitiveIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(VerifyConnectionIdOnStringResource)
                TEST_METHOD_PROPERTY(L"Description", L"Application.LoadComponent calls IComponentConnector.Connect exactly once per x:ConnectionId, passing the string value 'hello' for an x:String with x:ConnectionId and the element itself for an element, and the string is still assigned to Page.Tag, on both parser routes.")
            END_TEST_METHOD()
        };
    }
} } } }
