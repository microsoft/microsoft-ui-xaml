// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Control {

    class ControlApiIntegrationTests : public WEX::TestClass<ControlApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ControlApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ControlTypedPropertiesRoundTripThroughDependencyProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Control typed properties (BackgroundSizing, CharacterSpacing, ElementSoundMode, FontStretch, FontStyle, RequiresPointer, IsFocusEngagementEnabled, IsTextScaleFactorEnabled, TabNavigation, BorderBrush) and their static dependency property identifiers read and write the same values, including after ClearValue.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IsTemplateKeyTipTargetAttachedPropertyRoundTrips)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Control.IsTemplateKeyTipTarget defaults to false, round-trips through the attached accessors and the IsTemplateKeyTipTargetProperty identifier, and returns to false after ClearValue.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DerivedControlReceivesManipulationOverrides)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a derived Control with a translate ManipulationMode receives OnManipulationStarted, OnManipulationDelta and OnManipulationCompleted overrides, in order, for a mouse drag, with a cumulative translation in the drag direction.")
            TEST_METHOD_PROPERTY(L"TestPass:ExcludeOn", L"WindowsCore")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ControlSetValueRejectsInvalidValues)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a null FontFamily, a DefaultStyleKey change after the built-in style was applied and non-UIElement UserControl content are rejected with their exact errors and leave the previous values in place, while the same properties accept valid values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyValidationErrorsRaiseEventsForEachValidatingControlType)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that for a TextBox, PasswordBox, ComboBox and AutoSuggestBox in the tree, adding and removing validation errors (also while InputValidationMode is Disabled, and around ErrorTemplate and mode changes) raises one ValidationError event per error, in order, with that error and the control as sender, and keeps HasValidationErrors and the error count in step.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyValidationStatesFollowInputValidationKindAndMode)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that for TextBox, PasswordBox, ComboBox and AutoSuggestBox templates with an ErrorPresenter and the validation visual state groups, adding and removing errors moves the control between InlineErrors or CompactErrors (following InputValidationKind) and ErrorsCleared, that InputValidationMode Disabled goes to ValidationDisabled while keeping the errors and Auto shows them again, and that setting an ErrorTemplate without content while an error exists restores the error states and leaves the ErrorPresenter empty.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ClearingIsTemplateKeyTipTargetResetsKeyTipAnchor)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a control's KeyTip is placed at the template part marked with Control.IsTemplateKeyTipTarget, and at the control itself after the flag is cleared on that part.")
        END_TEST_METHOD()
    };

} } } } } }
