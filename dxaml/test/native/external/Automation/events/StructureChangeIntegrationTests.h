// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Events {

    class StructureChangeIntegrationTests : public WEX::TestClass<StructureChangeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(StructureChangeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"dd3493a5-54ef-4337-93bc-89b726406385")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test") //DCPP: Crash in Microsoft.UI.Input.dll!UIAutomationIslandForwarder::EnsureAutomationHostProvider(HWND__ * hwnd)
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyStructureChangeEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies UIA Structure change events.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyAutomaticStructureChangedEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies XAML fires the StructureChanged events automatically.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRemoveAndReinsertInSameTurnRaisesNoStructureChange)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that removing and re-inserting a child with a peer in the same turn raises no StructureChanged event for it, while a child that is only removed does.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyRemovalsFromSeveralParentsInOneTurnRaiseChildRemovedFromEach)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that removing a child reports ChildRemoved from its parent, that adding children to several parents in one turn (one of them inserted in the same turn) reports ChildAdded for each new child, and that removing children of two parents in one turn reports ChildRemoved from both.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()
    };

} } } } } }
