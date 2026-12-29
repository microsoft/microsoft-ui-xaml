// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include "WexTestClass.h"
#include "FakeDXamlCore.h"


namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Lifetime {
    class LifetimeUnitTests
    {
    public:
        BEGIN_TEST_CLASS(LifetimeUnitTests)
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_CLASS_CLEANUP(ClassCleanup)

        BEGIN_TEST_METHOD(CanInstantiateLifetimeObjects)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can instantiate lifetime objects.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CanWalkReferenceTrackers)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that we can walk reference tracker objects.")
        END_TEST_METHOD()
        
        BEGIN_TEST_METHOD(LockingTest)
            TEST_METHOD_PROPERTY(L"Description", L"Description")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PropertyReferenceCleanupDetachesBeforeRelease)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that property reference cleanup is detached before reentrant release callbacks.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemReferenceCleanupDetachesBeforeRelease)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that item reference cleanup is detached before reentrant release callbacks.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TrackerPtrBookkeepingDoesNotWaitForStaticLock)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that recording a tracker pointer in debug builds doesn't wait for the static lock, which an off-thread delete holds while it takes the reference locks.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GarbageCollectionFinishesWhileObjectIsAsked)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a garbage collection can finish while TryGetSafeReference asks an object for an interface. An object written in C# waits for the collection before it answers.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnreachableObjectIsNotAsked)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that TryGetSafeReference returns nothing for an object that a garbage collection gave up, and calls nothing on it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NativeObjectIsAskedWithoutExtraReference)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that TryGetSafeReference takes no extra reference on a composed object that isn't written in C#.")
        END_TEST_METHOD()

    private:

        DirectUI::FakeDXamlCore* m_dxamlCore;

    };

} } } } }
