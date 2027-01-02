// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    // Calls the ComboBox, ComboBoxItem and light-dismiss automation peers directly (no UIA client).
    class ComboBoxAutomationCoverageIntegrationTests : public WEX::TestClass<ComboBoxAutomationCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ComboBoxAutomationCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ClosedSelectedItemPeerUsesFaceplate)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that while a ComboBox is closed its selected item's peer is on screen with the faceplate's children and bounds and the other item peers are off screen with empty bounds, and that open items report their own bounds.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EditableComboBoxExposesValuePattern)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that only an editable ComboBox exposes the Value pattern, that the value is the selection box item and read-only when disabled or not editable, and that SetValue either applies the value or fails with UIA_E_INVALIDOPERATION and leaves the selection unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LightDismissPeerInvokeClosesDropDown)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a ComboBox peer has an invokable ComboBoxLightDismiss child only while open, and that invoking it closes the drop-down once without changing the selection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HelpTextFallsBackToPlaceholderWhenUnselected)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a ComboBox peer's help text is AutomationProperties.HelpText when set, else the PlaceholderText while nothing is selected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EditableComboBoxLabelNamesTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the TextBox in an editable ComboBox is named by the ComboBox's AutomationProperties.LabeledBy, in the default and in an app's template, also when the label is set, changed or cleared later, and that a name comes before the label, the header and the placeholder after it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EditableComboBoxTextBoxIgnoresUnusableLabel)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the TextBox in an editable ComboBox has the same name as without a label if the label fails, or if it is the ComboBox itself or a panel around it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SelectionPatternReportsSelectionRequired)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a ComboBox peer's Selection pattern requires a selection and disallows multiple selection with and without a selected item and when editable, and returns one selected element only while an item is selected.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ExpandCollapseOnDisabledComboBoxThrowsElementNotEnabled)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Expand and Collapse fail with UIA_E_ELEMENTNOTENABLED on a disabled ComboBox without changing it, and open and close it once enabled.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ComboBoxAutomationPeerCreatedForOwnerDescribesComboBox)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a ComboBoxAutomationPeer constructed for a ComboBox owns and describes it, and that its activation factory can be retrieved.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyComboBoxItemDataPeerSelectionAndScroll)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that AddToSelection on an item data peer of an open ComboBox without a selection selects the item and closes the drop-down once, that RemoveFromSelection succeeds and keeps the selection, and that in an open drop-down the ScrollItem and VirtualizedItem providers of unrealized item data peers bring their containers into the drop-down viewport without closing it or changing the selection.")
        END_TEST_METHOD()
    };

} } } } } }