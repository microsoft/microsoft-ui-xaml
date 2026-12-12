// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ScrollViewer {

    class ScrollViewerHeaderReassignmentIntegrationTests : public WEX::TestClass<ScrollViewerHeaderReassignmentIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ScrollViewerHeaderReassignmentIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ReplacingParentedHeadersReleasesOldHeaders)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing the displayed TopLeftHeader/TopHeader/LeftHeader of a loaded ScrollViewer unparents the old headers, lays out the new ones in the header slots, and the old headers can then be used by another ScrollViewer.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderAssociatedWithAnotherScrollViewerIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Assigning an element that is already a header of another ScrollViewer as a header fails and keeps the previous header displayed, for each header kind; once the other ScrollViewer releases it, the assignment succeeds.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeadersRepushedWhenScrollViewerReentersTree)
            TEST_METHOD_PROPERTY(L"Description", L"A ScrollViewer with headers that leaves and re-enters the tree after an animated view change still scrolls its content under a pinned top header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NearContentAlignmentAcceptedWithHeadersAfterViewportCreated)
            TEST_METHOD_PROPERTY(L"Description", L"With a header set and a manipulation viewport, changing the content alignment to Right/Bottom fails and back to Left/Top succeeds for each header kind, and the content stays laid out next to the header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GamepadPageNavigationRespectsHeaderObstruction)
            TEST_METHOD_PROPERTY(L"Description", L"Gamepad page-down navigation in a ScrollViewer with top and left headers scrolls the content and focuses an element below the original viewport that is not hidden under the top header.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }