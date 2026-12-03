// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace CommandBar {

    class CommandBarWrappedCommandsIntegrationTests : public WEX::TestClass<CommandBarWrappedCommandsIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CommandBarWrappedCommandsIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(WrappedPrimaryCommandsForwardVectorOperations)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the object collection the CommandBar template's primary ItemsControl displays forwards IndexOf, GetView, InsertAt, SetAt, RemoveAt, Append, RemoveAtEnd and Clear to the command collection it wraps, and forwards its VectorChanged notifications.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WrappedCommandsRejectNonCommandBarElements)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the wrapped primary command collection rejects Append, InsertAt, SetAt and IndexOf with an object that is not an ICommandBarElement and stays unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WrappedCommandsListPublicInterfacesFromGetIids)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that IInspectable::GetIids on the wrapped primary command collection reports the iterable, vector and observable vector of objects interfaces, and that every reported interface can be queried.")
        END_TEST_METHOD()
    };

} } } } } }
