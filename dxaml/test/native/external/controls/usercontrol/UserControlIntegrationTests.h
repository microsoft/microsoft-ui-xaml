// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace UserControl {

    class UserControlIntegrationTests : public WEX::TestClass<UserControlIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(UserControlIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")

            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a62e3c8d-69d4-44de-95b5-a62be5062286;57e0de30-efb3-4001-9ccc-b38032fd1974;bdc5c68b-03c1-4217-832c-4c09f99946f4")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        //
        // Platform:Any
        //
        BEGIN_TEST_METHOD(CanInstantiate)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully create a UserControl.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanEnterAndLeaveLiveTree)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully add/remove a UserControl from the live tree.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanSetAndGetContentProperty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can successfully get/set the UserControl.Content property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LoadingEventFiresOnUserControl)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the Loading event fires when the UserControl is measured for the first time.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ElementNameBindingOnUserControlSearchesParentScope)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an ElementName binding on a UserControl's own property finds an element of the scope the UserControl is placed in: it has no value while the UserControl is detached, resolves once it is added next to the source, follows source changes, and a binding declared in markup resolves on load.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ElementNameBindingInUserControlResourcesSearchesDefinitionScope)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an ElementName binding on a resource in UserControl.Resources resolves in the UserControl's own namescope (not the namescope the UserControl is placed in, which has an element with the same name) and follows source changes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ElementNameBindingOnNestedUserControlSearchesOuterUserControlScope)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an ElementName binding on a UserControl that is the content of another UserControl resolves in the outer UserControl's namescope, not in the namescope the outer UserControl is placed in (which has an element with the same name), and follows only that element's changes.")
        END_TEST_METHOD()

        //
        // Platform:Desktop
        //

        //
        // Platform:Phone
        //

    };

} } } } } }
