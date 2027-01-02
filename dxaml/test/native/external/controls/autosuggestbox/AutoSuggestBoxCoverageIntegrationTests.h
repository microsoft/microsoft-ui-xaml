// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace AutoSuggestBox {

    class AutoSuggestBoxCoverageIntegrationTests : public WEX::TestClass<AutoSuggestBoxCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(AutoSuggestBoxCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(InputValidationPropertiesAndEventsAreExposed)
            TEST_METHOD_PROPERTY(L"Description", L"Validates the AutoSuggestBox input validation surface (defaults, round trips, event add/remove) and that its required ValidationContext and ValidationCommand reach the TextBox part, so a text change consults the command for both controls.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PropertyAccessorsMatchDependencyPropertyValues)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that typed AutoSuggestBox property accessors agree with GetValue/SetValue, that ClearValue restores the default, and that TextBoxStyle, Text, PlaceholderText, Header and Description reach the TextBox part.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LegacyTemplatePartsMirrorSuggestionListAbove)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that with the legacy UpwardTransform and ListItemOrderTransform parts a list that opens above the TextBox is placed through UpwardTransform, the list and its items are mirrored, and Up selects the first suggestion.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TextBoxStyleWithoutContentElementPlacesSuggestionsBelowTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when the TextBox template has no ContentElement, a list that opens below the TextBox starts at its bottom edge, compensating for the list's top margin.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SuggestionTextComesFromTextMemberPathOrToString)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that keyboarding onto a suggestion puts its string representation, TextMemberPath member value or IStringable text into the TextBox, and that a TextMemberPath change applies to the next selection.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SuggestionListConsumesKeysFromNonItemFocus)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that with focus on a non-item element in the suggestion list, Left/Right are handled without moving focus and Enter submits the selected suggestion once and closes the list.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LightDismissOverlayInHostPopupIsAddedToLayoutRootWhileListOpen)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that for an AutoSuggestBox in an open Popup with LightDismissOverlayMode=On, opening the list inserts a non-hit-testable overlay with the theme brush as LayoutRoot's first child, closing removes it, and the cycle repeats.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TypingAfterKeyboardSelectionClearsHighlightedSuggestion)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that typing after keyboarding onto a suggestion clears the highlight without choosing another suggestion, so the next Down highlights the first suggestion again.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateWithoutTextBoxPartStillOpensSuggestionList)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an AutoSuggestBox whose template has no TextBox part still opens and closes its list programmatically, showing every item at the control's width.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SearchButtonSubmitsQueryWithoutSuggestionsListPart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the search button of an AutoSuggestBox whose template only has a TextBox raises QuerySubmitted with the text of the TextBox.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SuggestionListClosesWithoutSuggestionsListPart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the suggestion list closes when the list in the template has a name that AutoSuggestBox doesn't know.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InvokeSubmitsOwnTextWithoutTextBoxPart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a UI Automation client can submit the query of an AutoSuggestBox whose template has no TextBox part, and that QuerySubmitted then has the Text of the AutoSuggestBox.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EscapeClosesSuggestionListWithoutTextBoxPart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Escape in the app's own text box closes the suggestion list when the template has no TextBox part.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EscapeInSuggestionListClosesItWithoutTextBoxPart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Escape closes the suggestion list while a suggestion has the focus and the template has no TextBox part.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UpAtFirstSuggestionClearsSelectionWithoutTextBoxPart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Up on the gamepad takes back the selection of the first suggestion when the template has no TextBox part that could get the focus.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GamepadChoosesSuggestionWithoutSuggestionsPopupPart)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Down on the gamepad chooses a suggestion and leaves the focus in the TextBox when the list isn't shown because the template has no SuggestionsPopup part.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SuggestionIsChosenAfterInvokeWithoutTextBoxAndPopupParts)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a UI Automation invoke of an AutoSuggestBox whose template only has a SuggestionsList part ignores a selection made in QuerySubmitted, and that choosing a suggestion afterwards raises SuggestionChosen.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TemplateReplacedWhileTextBoxGetsItsTextIsKept)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an app can apply a template without a TextBox part while AutoSuggestBox copies its Text into the TextBox part of the previous template.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TextChangedArgsCheckCurrentTracksLatestChange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that AutoSuggestBoxTextChangedEventArgs.CheckCurrent is true only for the latest change's args, including inside the handler, and false for args no AutoSuggestBox raised.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TextChangedIsRaisedOncePerChangeWithEveryTemplate)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that TextChanged is raised once for each change of the text with the default template and after an app sets a second and a third one.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(TextChangeRightBeforeAnotherTemplateIsRaisedOnce)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that TextChanged is still raised, and only once, when the AutoSuggestBox gets another template between the change of the text and the event.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PendingTextChangedDoesNotReachReleasedAutoSuggestBox)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that an AutoSuggestBox that had a second template can be released right after a change of its text, before its TextChanged is raised.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SuggestionAreaHeightIsClampedToZeroWhenNoRoom)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that when the TextBox extends far beyond both edges of the available area, the suggestion container's MaxHeight is exactly 0 (never negative) with MaxSuggestionListHeight=-1, and positive again once the control fits.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReversedSuggestionListMirrorsSourceChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that with the default template a suggestion list that opens above the TextBox shows the suggestions in reverse order through a read-only view: replacing a suggestion raises exactly one ItemChanged at the mirrored index and updates the list, reading the view through First or GetView either enumerates the mirrored items or fails without changing the suggestions, and every modifying view member fails with E_NOTIMPL without changing the suggestions, and the view keeps mirroring the suggestions after the list stops showing it.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ReversedSuggestionListReleasesSourceSubscription)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the reversed suggestion view is released once the list opens below the TextBox even while an app handler is still registered on it, after which suggestion changes no longer reach that handler.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
