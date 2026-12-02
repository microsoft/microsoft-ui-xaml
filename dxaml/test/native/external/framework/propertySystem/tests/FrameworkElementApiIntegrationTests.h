// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    class FrameworkElementApiIntegrationTests : public WEX::TestClass<FrameworkElementApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(FrameworkElementApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(FrameworkElementStaticIdentifiersMatchTypedPropertiesAndTriggers)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the FrameworkElement focus-visual, focus, theme and ActualHeight dependency property identifiers are stable and read the same values as the typed properties, and that Triggers is an empty, stable collection.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LayoutNameAndThemeIdentifiersReadDistinctProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates, on a laid-out 100x40 element with RequestedTheme Default under a Dark parent, that the ActualWidth/ActualHeight, ActualTheme/RequestedTheme, MinWidth/MaxWidth and Name/Tag identifiers each read and write their own property.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DeferTreeRedefersRealizedElementAndRejectsOthers)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that FrameworkElement.DeferTree removes a realized x:Load element so FindName realizes it again, and rejects elements that were never deferred and null.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DisconnectChildrenRecursiveClearsDataContextTagAndChildren)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that VisualTreeHelper.DisconnectChildrenRecursive clears the local DataContext and Tag of the element and its descendants and removes their visual children.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FocusVisualSecondaryBrushRejectsNonSolidColorBrush)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that FrameworkElement.FocusVisualSecondaryBrush accepts a SolidColorBrush and rejects other brushes with E_INVALIDARG without changing the current value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(GoToElementStateCoreCalledDirectlyFails)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that calling the base FrameworkElement.GoToElementStateCore directly from a derived control (outside a VisualStateManager.GoToState call) fails with E_UNEXPECTED.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ArrangeOverrideReturningNonFiniteSizeFailsArrange)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Arrange fails with E_FAIL when ArrangeOverride returns a NaN or infinite size and succeeds again once ArrangeOverride returns a finite size.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ContentAutomationNameUsesStringableContent)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the automation name of a Button whose content is a non-XAML object comes from the object's IStringable.ToString and follows content changes.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(KeyboardNavigationBetweenGroupItemsKeepsColumn)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that in a grouped ListView with a StackPanel items panel (GroupItem containers) and one-row VariableSizedWrapGrid group panels, Down and Up arrows move keyboard focus to the item in the same column of the next and previous group.")
        END_TEST_METHOD()
    };

} } } } } }
