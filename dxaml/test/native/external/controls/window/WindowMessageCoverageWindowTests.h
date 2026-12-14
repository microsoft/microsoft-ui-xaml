// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    // System keyboard handling for content of a desktop Window: Alt+F4 must reach the system so it requests the close.
    class WindowMessageCoverageWindowTests : public WEX::TestClass<WindowMessageCoverageWindowTests>
    {
    public:
        BEGIN_TEST_CLASS(WindowMessageCoverageWindowTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a62e3c8d-69d4-44de-95b5-a62be5062286")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Class")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(AltF4InWindowContentRequestsAppWindowClose)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Alt+F4 pressed while a Button in a desktop Window has keyboard focus raises AppWindow.Closing once (cancelled, so the Window stays open and Window.Closed is not raised), that F4 alone does not, that Alt+F4 still raises AppWindow.Closing exactly once when app code marks the F4 key-down handled, and that Window.Close then raises Window.Closed once.")
        END_TEST_METHOD()
    };

} } } } } }
