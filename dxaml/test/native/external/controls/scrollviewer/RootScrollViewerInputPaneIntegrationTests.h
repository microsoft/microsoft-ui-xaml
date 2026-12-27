// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class RootScrollViewerInputPaneIntegrationTests : public WEX::TestClass<RootScrollViewerInputPaneIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(RootScrollViewerInputPaneIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ValidateSimulatedInputPaneRepositionsOpenFlyout)
            TEST_METHOD_PROPERTY(L"Description", L"Showing and hiding the input pane while a Flyout is open keeps it open, does not move it down while the pane is shown, and puts it back where it was once the pane hides.")
        END_TEST_METHOD()
    };

} } } } } }
