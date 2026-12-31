// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace AutomationPeer {

    class HyperlinkAutomationPeerPropertiesIntegrationTests : public WEX::TestClass<HyperlinkAutomationPeerPropertiesIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(HyperlinkAutomationPeerPropertiesIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_CLASS_PROPERTY(L"IsolationLevel", L"Test")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyHyperlinkPeerReportsAutomationProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the HyperlinkAutomationPeer of a hyperlink in a TextBlock: empty AcceleratorKey/AccessKey/HelpText/ItemStatus/ItemType, LiveSetting Off, no LabeledBy, content element and enabled by default; after setting the AutomationProperties it returns each value (LabeledBy is the label's peer), AccessKey is 'Alt, K' from TextElement.AccessKey unless a local AutomationProperties.AccessKey (also an empty one) overrides it, IsContentElement follows AccessibilityView, the peer provides Invoke but not Value, and a UIA client reads the same HelpText and AccessKey.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHyperlinkPeerForEmptyDetachedAndReleasedHyperlinks)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a hyperlink without text still has a peer, that a non-empty hyperlink's peer reports a clickable point on its text, that a hyperlink's peer is on screen while the hyperlink is in a visible TextBlock and off screen after it is removed, and that the peer fails with UIA_E_ELEMENTNOTAVAILABLE once the hyperlink is released.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyOverflowTextPatternRangeFromChildForHyperlinkInOverflow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the UIA text pattern of a RichTextBlockOverflow returns the hyperlink's text for RangeFromChild of a hyperlink displayed in the overflow, and no range for an element that is not one of its children.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyTextBlockPeerChildrenLeaveTextOnlyTextBlocksUnchanged)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that enumerating the peer children of a TextBlock that only has Text (plain, changed after load, or with a TextHighlighter) returns no children and causes no layout pass, that a selectable TextBlock (whose inlines exist) has no children either, that RangeFromPoint of the text pattern returns a range in the text afterwards, and that the Inlines then hold a Run with the current text and a hyperlink appended to them is a child.")
        END_TEST_METHOD()
    };

} } } } } }
