// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Commanding {

    class XamlUICommandCoverageIntegrationTests : public WEX::TestClass<XamlUICommandCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlUICommandCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(StaticPropertyIdentifiersAndAccessKeyRoundTrip)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the XamlUICommand static dependency property identifiers are available and distinct, that GetValue through each identifier agrees with the typed property (defaults, typed writes and SetValue writes), and that AccessKey round-trips through the typed accessors and ClearValue.")
        END_TEST_METHOD()
    };

} } } } } }