// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Hub {

    // Hub with a StackPanel "Panel" template part, section collection operations, scrolling, re-templating,
    // orientation, keyboard navigation, the Hub and HubSection automation peers and Ctrl+wheel zoom-out from a Hub.
    class HubCoverageIntegrationTests : public WEX::TestClass<HubCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(HubCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(StackPanelHubTracksSectionCollectionChanges)
            TEST_METHOD_PROPERTY(L"Description", L"With a StackPanel Panel part, inserting, removing, replacing, clearing and appending sections keeps the panel children and SectionHeaders in the Sections order and detaches removed sections.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ScrollToSectionInStackPanelHubScrollsBothOrientations)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollToSection on a StackPanel Hub scrolls the section to the start of the viewport, horizontally and, after switching Orientation, vertically.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ScrollToSectionBeforeLoadIsAppliedOnLoad)
            TEST_METHOD_PROPERTY(L"Description", L"ScrollToSection called before the Hub is loaded is applied once its panel loads; a request for a section removed before loading is dropped.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RetemplateAndOrientationKeepSectionsAndIdentifiersMatch)
            TEST_METHOD_PROPERTY(L"Description", L"Replacing the template (ItemsStackPanel to StackPanel to StackPanel) moves the sections to the new panel and empties the old one; Orientation switches the Vertical visual state; typed properties match their identifiers.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnsupportedPanelPartFailsTemplateApplication)
            TEST_METHOD_PROPERTY(L"Description", L"A template whose Panel part is a VariableSizedWrapGrid fails to apply, while a StackPanel Panel part applies.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlHubContentRejectsNonSectionChild)
            TEST_METHOD_PROPERTY(L"Description", L"Hub markup with a non-HubSection child fails to load, while HubSection children load, in order, into the HubSectionCollection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HubAutomationPeerExposesScrollPatternAndHeaderName)
            TEST_METHOD_PROPERTY(L"Description", L"HubAutomationPeer returns the Hub ScrollViewer's Scroll pattern, reports a string Header as its name and no name for a non-string value Header.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HubAutomationPeerNameComesFromHeaderElement)
            TEST_METHOD_PROPERTY(L"Description", L"HubAutomationPeer returns the text of a TextBlock Header as its name, also after the text or the Header changed. A data object as Header gives no name and no error. A label or a name from the app wins.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HubSectionAutomationPeerNameComesFromHeaderElement)
            TEST_METHOD_PROPERTY(L"Description", L"HubSectionAutomationPeer returns the text of a TextBlock Header as its name, also after the text or the Header changed. A data object as Header gives no name and no error. A label or a name from the app wins.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerticalHubUpDownMovesBetweenSections)
            TEST_METHOD_PROPERTY(L"Description", L"In a vertical Hub, Down/Up and PageDown/PageUp move focus to the next/previous section header and scroll it into view; Left/Right do nothing.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ZoomInToUnfocusableSectionFallsBackToNearbySection)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming into a Hub whose destination section cannot take focus focuses the next section's header, or (for the last section) the last focusable element of the previous section, and the destination section is then scrolled into view, also when no section can take focus.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ZoomInWithoutDestinationOrFromOutsideFocus)
            TEST_METHOD_PROPERTY(L"Description", L"Zooming into a Hub from the tile of a section without a header focuses and shows the first section; a programmatic zoom-in while focus is outside the SemanticZoom scrolls to the destination section and leaves focus where it is.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(CtrlWheelOverHubZoomsOutFromClosestSectionHeader)
            TEST_METHOD_PROPERTY(L"Description", L"Ctrl+wheel over a section of a Hub used as SemanticZoom.ZoomedInView zooms out and reports that section's header as the destination item (the Hub provides no source item).")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ArrowKeysSkipSectionWithoutHeader)
            TEST_METHOD_PROPERTY(L"Description", L"In a horizontal Hub, Right from the first section's header skips a section without a header and focuses the third section's header; Left from there skips it again back to the first.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DefaultSectionIndexOutOfRangeFailsPanelLoad)
            TEST_METHOD_PROPERTY(L"Description", L"A Hub whose DefaultSectionIndex is not smaller than its section count loads without scrolling or moving focus to any section; only the E_INVALIDARG its panel load reports is handled and its count logged, because whether it reaches Application.UnhandledException depends on the test host; any other unhandled error fails the test.")
        END_TEST_METHOD()
    };

} } } } } }
