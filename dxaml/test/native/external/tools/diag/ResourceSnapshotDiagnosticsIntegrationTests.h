// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <memory>
#include <wrl\module.h>
#include <wil\resource.h>
#include "XamlOM.WinUI.h"
#include <TestCleanupWrapper.h>
#include "XamlDiagnosticsHelper.h"
#include "XamlDiagnosticsTestBase.h"

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        class ResourceSnapshotDiagnosticsIntegrationTests : public BaseTestClass<ResourceSnapshotDiagnosticsIntegrationTests>
        {
        public:
            BEGIN_TEST_CLASS(ResourceSnapshotDiagnosticsIntegrationTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"ArtifactUnderTest", L"sdk\\inc\\xamlom.idl")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
                TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
                TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
                TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_CLASS_CLEANUP(ClassCleanup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(ResourceSnapshotCountersTrackXamlObjectAllocations)
                TEST_METHOD_PROPERTY(L"Description",
                    L"IXamlDiagnosticsPrivate::GetResourceSnapShot rejects a null snapshot, reports the native allocation counters "
                    L"that the allocation test hooks read, and its counters grow while XAML objects are created and held and "
                    L"the outstanding counters drop when they are released.")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ObjectRegisteredOffUIThreadHasNoDispatcherQueueAndPropertyEditsApply)
                TEST_METHOD_PROPERTY(L"Description",
                    L"An element registered with XAML Diagnostics from a thread without XAML has no dispatcher queue, while one registered "
                    L"from the UI thread has the UI thread's queue; setting, reading and clearing a property through either handle changes the element.")
            END_TEST_METHOD()
        };
    }
} } } } }
