// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

    // Print preview of pages that contain open popups.
    class PopupPrintPreviewCoverageIntegrationTests : public WEX::TestClass<PopupPrintPreviewCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PopupPrintPreviewCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyPrintPreviewIncludesOpenParentedPopupContent)
            TEST_METHOD_PROPERTY(L"Description", L"Print preview of a page prints the open popups parented inside that page at their page position, every time the page is printed, and never prints an unparented open popup or another page's popup.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrintPreviewRecoversFromLostTargetAndRejectsAssociatedPage)
            TEST_METHOD_PROPERTY(L"Description", L"When the preview pane reports D2DERR_RECREATE_TARGET for a drawn page, the print preview recreates its render target and draws the page again; a preview page that is the child of a popup outside the tree is rejected by SetPreviewPage and nothing is drawn.")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()
    };

} } } } } }
