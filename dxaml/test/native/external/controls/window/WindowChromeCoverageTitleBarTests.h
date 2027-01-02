// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Window {

    // WindowChrome behavior of a desktop Window that WindowIntegrationTests does not reach: the custom title bar's drag
    // region while ContentDialogs are shown, and the private WindowChrome activation factory.
    class WindowChromeCoverageTitleBarTests : public WEX::TestClass<WindowChromeCoverageTitleBarTests>
    {
    public:
        BEGIN_TEST_CLASS(WindowChromeCoverageTitleBarTests)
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

        BEGIN_TEST_METHOD(ContentDialogSuspendsAndRestoresCustomTitleBarDragRegion)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a ContentDialog shown in a desktop Window with a custom title bar withdraws the title bar's caption drag region while it is open and restores the same region when it closes, on every show, without touching other caption regions.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(StackedContentDialogsKeepCustomTitleBarDragRegionWithdrawn)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when a ContentDialog closes while another one is still open, the custom title bar stays withdrawn as a drag region until the last dialog closes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(WindowChromeFactoryCreatesDetachedChromeForWindow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the private WindowChrome factory rejects a null or off-thread call, and creates a new, non-focusable, inactive WindowChrome per call that is not attached to the Window and leaves the Window's own chrome and content unchanged.")
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()
    };

} } } } } }
