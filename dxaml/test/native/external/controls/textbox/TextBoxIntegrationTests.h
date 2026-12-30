// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once
#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace TextBox {

    class TextBoxIntegrationTests : public WEX::TestClass<TextBoxIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(TextBoxIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"a62e3c8d-69d4-44de-95b5-a62be5062286;57e0de30-efb3-4001-9ccc-b38032fd1974;cbb6c59f-3ce2-4ed3-8eaa-f598566c2755")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ClearButton)
            TEST_METHOD_PROPERTY(L"Description", L"Checks that the TextBox clear all button is visible and erases text.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"BVT", L"True")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ClearButtonOnXBox)
            TEST_METHOD_PROPERTY(L"Description", L"Checks that when on XBox the clear all button is not visible")
                                                          // since we're faking the platform anyway.
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method") // This test mocks the platform -- isolate it to avoid instability
            TEST_METHOD_PROPERTY(L"Ignore", L"TRUE")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ChangeViewInInnerScrollViewer)
            TEST_METHOD_PROPERTY(L"Description", L"Exercises the ChangeView method on the TextBox's inner ScrollViewer and scrolls it with the mouse wheel.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"TestPass:MaxOSVer", WINDOWS_OS_VERSION_22H2) // This test is currently failing on 23h2.
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyContextMenuAppearsAtCaretWithShiftF10)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that using Shift+F10 to show the context menu shows it at the caret position, rather than below the control.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyContextMenuRaisesCutCopyPasteEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that using the context menu buttons to cut, copy, and paste raises the associated events.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPressAndHoldOnlyShowsContextMenu)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that the press-and-hold gesture brings up the context menu, and not the selection flyout.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
        
        BEGIN_TEST_METHOD(VerifySelectingTextWithTouchShowsSelectionFlyout)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that selecting text with touch shows the selection flyout.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyHwndFromElementIsFocusedOne)
            TEST_METHOD_PROPERTY(L"Description", L"Checks if window element is attached to equal the one in focus when textbox has the same.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InputValidationCommandCanValidateFollowsErrorsAndModes)
            TEST_METHOD_PROPERTY(L"Description", L"Validates InputValidationCommand's default properties and that CanValidate reflects the validation control's errors and the command and control InputValidationMode values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(InputValidationCommandRejectsNullControl)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that InputValidationCommand.CanValidate and Validate reject a null validation control with E_INVALIDARG.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedInputValidationCommandOverridesRunOnTextChange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that changing TextBox.Text calls the ValidationCommand's CanValidateCore override and only calls ValidateCore when CanValidateCore returns true.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MinLinesMaxLinesDefaultsAndValidation)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MinLines/MaxLines defaults, metadata, validation of values < 1, and MaxLines < MinLines precedence.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MinLinesGrowsEmptyAndShortTextBox)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MinLines grows empty and short TextBox proportionally and resets cleanly to default.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MaxLinesCapsMultilineAndEnablesVerticalScrolling)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MaxLines caps multiline and wrapped TextBox height, enables vertical scrolling, caps stretched layout, and resets cleanly.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MinLinesEqualsMaxLinesFixedHeightAndDynamicChanges)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MinLines == MaxLines fixed height across text growth, FontSize/FontFamily changes, and Padding/BorderThickness/Header chrome.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MinLinesMaxLinesPrecedenceWithExplicitHeightProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies locally set Height, MinHeight, and MaxHeight take precedence over MinLines/MaxLines and clearing them restores line-based sizing.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MaxLinesWithTallerFallbackFontDoesNotClipLines)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MaxLines uses RichEdit laid-out line metrics so taller fallback fonts are not clipped.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MinLinesMaxLinesPreservedWhenHeightSetToNaN)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies setting local Height to NaN (as OnHeightAnimationCompleted does) does not disable MinLines or MaxLines.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MinLinesMaxLinesRestoredAfterSourceOnlyClearValue)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies source-only SetValue and ClearValue on MinHeight and MaxHeight immediately suppress and restore MinLines/MaxLines.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MaxLinesCapsWrappedPlaceholderText)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies a wrapped PlaceholderText taller than MaxLines does not inflate chrome height or bypass the MaxLines cap.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MaxLinesRespectsStyleMinHeightAndSmallFont)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MaxLines never caps below effective style MinHeight for small fonts or custom style MinHeight setters.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MaxLinesOneAndTwoWithAutoVerticalScrollBar)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MaxLines=1 and MaxLines=2 with Auto vertical scrollbar one line over limit do not inflate height or cycle.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MaxLinesPreservesCustomTemplateOuterChrome)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MaxLines preserves outer wrapper, Grid Padding/Border, RowSpacing, and fixed/min rows in custom templates.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MinLinesMaxLinesLargeDocumentEditing)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies MinLines/MaxLines sizing stays accurate when editing a large multiline document without width changes.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

    private:
        void ClearButtonHelper(bool clearButtonExpected) const;
    };

} } } } } }
