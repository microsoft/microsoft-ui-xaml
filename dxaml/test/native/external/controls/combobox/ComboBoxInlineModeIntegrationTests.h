// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    // Covers the legacy small-form-factor ComboBox modes that a ComboBox switches to when its template has the
    // ItemsPresenterHost (Canvas), ItemsPresenter, ItemsPresenterTranslateTransform and FlyoutButton parts:
    // "inline" mode (5 items or fewer, the list expands in place) and "full" mode (more items, a ListPickerFlyout).
    class ComboBoxInlineModeIntegrationTests : public WEX::TestClass<ComboBoxInlineModeIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ComboBoxInlineModeIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(InlineTemplateOpensAndClosesInPlaceViaFlyoutButton)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an inline ComboBox opens in place programmatically and by a click on its FlyoutButton part: it takes focus only from outside, expands the items host to the whole list and goes to Highlighted/InlineNormal/Opened, and on close shrinks the host to the selected row.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InlineHostFollowsPresenterAndParentSizes)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an inline ComboBox clips its items host to the host's parent, sizes the host to the items when it is not stretched, and widens the items to a wider host parent without resizing a stretched host.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InlineSelectionChangeWhileClosedUpdatesSelectionBox)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a selection change on a closed inline ComboBox updates SelectionBoxItem/SelectionBoxItemTemplate and slides the items to the selected row, and that clearing it shows the placeholder state.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ItemsCrossingInlineThresholdSwitchPresenterMode)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that adding an item closes an open inline ComboBox, that a sixth item switches to full mode (the ItemsPresenter leaves the host), and that removing it restores the ItemsPresenter at its host index, or at the end of a shorter host.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RetemplatingInlineComboBoxReleasesSmallFormFactorParts)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that after an inline ComboBox is retemplated with the default template, clicking the old template's FlyoutButton no longer opens it and the ComboBox opens its regular popup.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FullModeTemplateOpensListPickerAndCancelsOnClose)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a small-form-factor ComboBox with more than five items opens a ListPickerFlyout, that a programmatic close cancels it, raising DropDownClosed once without changing the selection, and that picking an item in the reopened picker selects it and closes the ComboBox.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()
    };

} } } } } }