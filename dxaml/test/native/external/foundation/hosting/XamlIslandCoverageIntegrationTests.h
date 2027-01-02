// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Hosting {

    class XamlIslandCoverageIntegrationTests : public WEX::TestClass<XamlIslandCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlIslandCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyShouldConstrainPopupsToWorkAreaPerIsland)
            TEST_METHOD_PROPERTY(L"Description", L"XamlIsland.ShouldConstrainPopupsToWorkArea defaults to true and is stored per island (a XamlIsland created with RoActivateInstance included): each island reads back its own value and the size of the popup-available monitor rect of its content is the work-area size when true and the full monitor size when false.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMembersOfClosedIsland)
            TEST_METHOD_PROPERTY(L"Description", L"After Close, Content, ContentIsland, SystemBackdrop and the composition backdrop brush are null; setting Content, SystemBackdrop or the brush to null does nothing and anything else fails with E_UNEXPECTED; ShouldConstrainPopupsToWorkArea stays true, and Close can be called again.")
        END_TEST_METHOD()
    };

} } } } } }
