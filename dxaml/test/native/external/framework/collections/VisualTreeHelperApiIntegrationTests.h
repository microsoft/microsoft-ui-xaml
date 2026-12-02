// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    class VisualTreeHelperApiIntegrationTests : public WEX::TestClass<VisualTreeHelperApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(VisualTreeHelperApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(GetOpenPopupsForWindowReturnsStableViewOfOpenPopups)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that VisualTreeHelper.GetOpenPopups for a Window returns a non-null view whose entries are all open popups, that repeated calls return the same popups, and that a popup closed in that window is not reported. Which window popups are included is not asserted; the window's open popup is checked through GetOpenPopupsForXamlRoot.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ChildAndParentQueriesRejectInvalidArguments)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that VisualTreeHelper child queries reject a non-UIElement reference with E_UNEXPECTED, GetParent of a detached non-UIElement returns null, and GetParent skips non-UIElement ancestors of an inline-hosted element.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
