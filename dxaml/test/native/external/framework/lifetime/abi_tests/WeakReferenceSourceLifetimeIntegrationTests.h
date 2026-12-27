// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Lifetime {

    class WeakReferenceSourceLifetimeIntegrationTests : public WEX::TestClass<WeakReferenceSourceLifetimeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(WeakReferenceSourceLifetimeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPegFromTrackerSourceDoesNotRootObject)
            TEST_METHOD_PROPERTY(L"Description", L"IReferenceTracker.PegFromTrackerSource succeeds repeatedly on an off-tree and an in-tree element, leaves the tree unchanged, and does not keep either element alive once the tracker source has completed a tracking cycle and every reference is released.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTryGetSafeTrackerValueRejectsInvalidArguments)
            TEST_METHOD_PROPERTY(L"Description", L"ITrackerOwner rejects a null out pointer, a null handle and a handle owned by another object (with and without handles of its own) without touching the owner's handle, which keeps its value until the owner clears it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTrackerOwnerRejectsCallsOffUIThread)
            TEST_METHOD_PROPERTY(L"Description", L"ITrackerOwner calls from a non-UI thread fail with RPC_E_WRONG_THREAD (TryGetSafeTrackerValue returns FALSE with a null value) and leave the handle and its value unchanged.")
        END_TEST_METHOD()
    };

} } } } } }
