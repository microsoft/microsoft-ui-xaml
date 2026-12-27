// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Lifetime {

    class ReferenceTrackerManagerIntegrationTests : public WEX::TestClass<ReferenceTrackerManagerIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ReferenceTrackerManagerIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\Microsoft.UI.Xaml.hosting.referencetracker.idl")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyReferenceTrackerManagerQueryInterfaceContract)
            TEST_METHOD_PROPERTY(L"Description", L"Two XAML objects return the same IReferenceTrackerManager; it answers QueryInterface for IUnknown and IReferenceTrackerManager with that identity, rejects other interfaces with E_NOINTERFACE and a null out pointer, and still runs a tracking cycle through the QI result.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFindWalkIdWrapStillReportsTargets)
            TEST_METHOD_PROPERTY(L"Description", L"Acting as a tracker runtime, 65536 FindTrackerTargets walks in one tracking cycle wrap the find-walk id; the object walked first is walked again after the wrap and reports its tracker target, every other walk reports its target exactly once, and the tracker values survive the cycle.")
        END_TEST_METHOD()
    };

} } } } } }
