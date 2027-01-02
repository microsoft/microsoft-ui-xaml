// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ListViewBaseConnectedAnimations {

    class TryStartConnectedAnimationOperationCoverageIntegrationTests : public WEX::TestClass<TryStartConnectedAnimationOperationCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TryStartConnectedAnimationOperationCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncCompletesAtOnceForRealizedItem)
            TEST_METHOD_PROPERTY(L"Description", L"ListViewBase.TryStartConnectedAnimationAsync for an item that already has a container with the named element returns an operation that has completed with the result of starting the animation; its Completed property is null until the app sets a handler, and a handler set afterwards is invoked once.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncWaitsForElementAndCanBeCanceled)
            TEST_METHOD_PROPERTY(L"Description", L"When the container has no element with the requested name the operation stays pending; canceling it completes it as canceled, invoking the Completed handler once, and later container changes for the item neither revive it nor disturb the list.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncFailsWhenContainerHasNoNamedElement)
            TEST_METHOD_PROPERTY(L"Description", L"A pending operation for an item whose container is prepared again without the named element completes with the invalid-argument error, invoking the Completed handler once; asking for its results gives that error too.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncStartsOnceItemIsRealized)
            TEST_METHOD_PROPERTY(L"Description", L"An operation for an item without a container stays pending until the list realizes the item, then starts the animation on the named element and completes with its result, invoking the Completed handler once. The name that was passed is only valid during the call.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncCanBeClosedOnceItIsOver)
            TEST_METHOD_PROPERTY(L"Description", L"An operation that completed during the call, was canceled or completed after a wait can be closed, twice and in its own Completed handler too; canceling it in that handler has no effect.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncCanBeCanceledOnAnotherThread)
            TEST_METHOD_PROPERTY(L"Description", L"A pending operation can be canceled and closed on a thread other than the list's: the Completed handler is invoked once with the canceled status, and the list realizes the item afterwards.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncStartsWhenAppLetsGoOfOperation)
            TEST_METHOD_PROPERTY(L"Description", L"A pending operation that the app holds no reference to still starts the animation and invokes the Completed handler when the list realizes the item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncGivesUpWhenItemNeverComes)
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryStartConnectedAnimationAsyncEndsWaitWhenXamlShutsDown)
            TEST_METHOD_PROPERTY(L"Description", L"When XAML shuts down while an operation waits, the operation completes with false during the shutdown, invoking the Completed handler once.")
        END_TEST_METHOD()
    };

} } } } } }
