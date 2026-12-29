// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    class ComboBoxCoverageIntegrationTests : public WEX::TestClass<ComboBoxCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ComboBoxCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(PropertyAccessorsMatchDependencyPropertyValues)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the typed ComboBox property accessors agree with GetValue on the public DependencyProperty identifiers, that ClearValue restores the previous value, and that SelectionBoxItem/SelectionBoxItemTemplate follow the selection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InputValidationPropertiesAndEventsAreExposed)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ErrorTemplate, InputValidationKind/Mode round-trip, ValidationErrors is an empty stable collection, validation handlers can be added and removed, and ValidationContext/ValidationCommand flow to the editable TextBox.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(BackButtonPressClosesOpenDropDownAsCancel)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a back button press on an open ComboBox is handled, closes it and restores the selection committed before it opened.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedComboBoxOverridesSeeDropDownOpenedAndClosed)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a derived ComboBox's OnDropDownOpened/OnDropDownClosed overrides run once per open and close, that the base implementation raises the public events, and that skipping it suppresses them.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InputOverridesHandledOrDisabledSkipComboBoxActions)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that key, wheel and pointer input that a derived ComboBox marks handled or disables the control for before the base call neither changes the selection nor opens the drop-down.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MouseClickInEditableTextKeepsDropDownClosed)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that clicks on an editable ComboBox and on its text keep the drop-down closed and focus in the text box, and mark the tap handled.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RightClickDoesNotOpenDropDown)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a right click on a ComboBox leaves RightTapped unhandled and does not open it, while a left click still does.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RotatedParentPopupOpensWithinWindow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the drop-down of a ComboBox in the corner of a parent rotated by 0, 90, 180 and 270 degrees (square window) and by 90 and 270 degrees (non-square window) opens inside the window, anchored at the ComboBox, with the same size in every orientation of the square window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(OpenDropDownHandlesTabCtrlSpaceAndHorizontalArrows)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an open ComboBox handles Left/Right without changing state, clears the selection on Ctrl+Space, and on Tab closes and moves focus to the next tab stop.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ClosedComboBoxOpensWithF4AndAltArrow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a closed ComboBox opens on F4 and Alt+Down but not on Shift+F4 (unhandled), that Down changes the selection instead, and that an editable ComboBox opens on Down.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RightToLeftPopupStaysInsideWindow)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the drop-down of a right-to-left ComboBox at the window edge with wide items opens inside the window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateWithoutOptionalPartsSupportsEditing)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an editable ComboBox whose template lacks the Background, DropDownOverlay and EditableText parts ignores clicks and typing, opens and closes programmatically, and shows a programmatic selection.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HeaderPointerInteractionDoesNotActivateComboBox)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that PointerOver follows the pointer between header and body, and that clicking a Button in the header clicks it without opening the drop-down.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(NestedComboBoxInHeaderDoesNotLeakTargetClassification)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that hovering and opening a ComboBox hosted inside another ComboBox's Header isolates PointerOver and focus-driven drop-down classification between the inner and outer ComboBoxes.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ConstrainedPopupRepositionsNearWindowEdges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a drop-down constrained to the window opens above an editable ComboBox at the bottom edge, moves inside the window for a ComboBox past the left edge, and honors a negative left margin on its border inside the window.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EditableEscapeRestoresCommittedCustomValue)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Escape on a closed editable ComboBox is handled and keeps its custom value, that Escape on the open drop-down restores the committed custom value, and that clearing Text keeps the selection.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UIElementItemFaceplateReturnsContentOnRemoval)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a selected ComboBoxItem's UIElement content moves between the faceplate and the open list, and that removing the item returns its content and clears the selection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateWithoutPopupPartDoesNotOpenPopup)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a ComboBox whose template has no Popup part raises DropDownOpened/Closed without opening a popup and still changes its selection with the keyboard.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EditableSearchHonorsSelectionChangedTrigger)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that typing in an editable ComboBox only highlights the match with SelectionChangedTrigger Committed and selects it with Always, and that clearing the text and tabbing away keeps the selection.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TypeAheadHandlesStringableAndUnstringableItems)
            TEST_METHOD_PROPERTY(L"Description", L"Validates type-ahead on IStringable items and on custom property provider items with a null display member, that an unmatched character keeps the selection, and that the search stops at an item without a string form.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MaxDropDownHeightUpdatesOpenPopup)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that lowering MaxDropDownHeight while open shrinks the drop-down and makes it scrollable, and that an infinite value shows every item.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IsEditablePropertyIdentifierDrivesEditableMode)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that setting and clearing IsEditableProperty switches editable mode on and off.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DegenerateComboBoxesOpenAndCloseDropDown)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that editable and non-editable ComboBoxes without items and zero-height ComboBoxes (with and without a Background template part) open and close, raising DropDownOpened/Closed once each.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RetemplatedComboBoxKeepsSelectionAndUsesNewPopup)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that removing and re-applying the template of a ComboBox that was opened before keeps its selection and opens and closes the new template's popup, leaving the old popup closed.")
        END_TEST_METHOD()
    };

} } } } } }