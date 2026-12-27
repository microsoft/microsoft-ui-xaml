// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <collection.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Enterprise { namespace ItemsControl {

    // Validates ItemsControl.GroupStyleSelector: a derived selector chooses the GroupStyle per group, a null choice
    // falls back to the GroupStyle collection, and the base GroupStyleSelector selects nothing.
    class GroupStyleSelectorIntegrationTests : public WEX::TestClass<GroupStyleSelectorIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(GroupStyleSelectorIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(DerivedGroupStyleSelectorChoosesHeaderPerGroup)
            TEST_METHOD_PROPERTY(L"Description", L"In an ItemsStackPanel ListView a GroupStyleSelector subclass is asked for every group (level 0, the CollectionViewGroup) and that group's header uses the chosen GroupStyle's header template; a group for which it returns the base result (null) uses the GroupStyle collection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BaseGroupStyleSelectorSelectsNothing)
            TEST_METHOD_PROPERTY(L"Description", L"A plain GroupStyleSelector returns null from SelectGroupStyle, so a ListView using it takes its headers from the GroupStyle collection; it reports its runtime class and queryable interfaces.")
        END_TEST_METHOD()
    };

} } } } } }
