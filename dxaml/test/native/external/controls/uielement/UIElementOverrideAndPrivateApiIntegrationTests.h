// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace UIElement {

    class UIElementOverrideAndPrivateApiIntegrationTests : public WEX::TestClass<UIElementOverrideAndPrivateApiIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(UIElementOverrideAndPrivateApiIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyDisconnectChildrenRecursiveCallsOnDisconnectVisualChildren)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that VisualTreeHelper.DisconnectChildrenRecursive calls an app OnDisconnectVisualChildren override while the element still has its visual children, clears those children, and clears the FrameworkElement state of the disconnected subtree only.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrivateStaticsInternalIsEnabled)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that IUIElementStaticsPrivate.InternalPutIsEnabled coerces the IsEnabled state of an element's descendant controls (raising IsEnabledChanged) without overriding a control's own IsEnabled=false, and that InternalGetIsEnabled reports the effective state.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyFindSubElementsForTouchTargetingBaseImplementation)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the base UIElement.FindSubElementsForTouchTargeting implementation, called from a derived class, returns null for live and detached elements.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyLayoutAndSetterArgumentValidation)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Measure/Arrange reject NaN and infinite arguments, and that AccessKeyScopeOwner and XamlRoot reject invalid values, leaving the element state unchanged.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCreatePeerForElementPropagatesOverrideFailure)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that FrameworkElementAutomationPeer.CreatePeerForElement fails when the OnCreateAutomationPeer override throws, does not cache the failure, and caches the peer of a later successful call.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyManipulationModeFromResourceAndInvalidValues)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ManipulationMode can be set from a ManipulationModes resource, and that SetValue rejects a string or a brush value with E_INVALIDARG and keeps the previous mode, while a boxed ManipulationModes value is accepted; a ManipulationModes resource combining System with both translation and scaling (System,TranslateX,Scale) fails the markup load with E_XAMLPARSEFAILED, while System,Scale is applied.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyDisablingAllGesturesDestroysInteractionEngine)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that with every gesture disabled a mouse click raises PointerPressed but no Tapped, DoubleTapped or RightTapped, and that re-enabling IsTapEnabled makes the next click raise exactly one Tapped.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyContextFlyoutEntersAndLeavesWithOwnerWhenNotDeferred)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that with the test data turning PerfOptIn and DeferContextFlyoutInit off (DeferContextFlyoutInit reported disabled is asserted), an element whose ContextFlyout enters, leaves and re-enters the live tree with it can afterwards open that flyout at the owner (Opened, IsOpen, item loaded) and close it (Closed, IsOpen false).")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Data:PerfOptIn", L"{false}")
            TEST_METHOD_PROPERTY(L"Data:XamlOptionalChanges", L"{DeferContextFlyoutInit:false}")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInfiniteDesiredSizeFailsMeasure)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that Measure fails with E_UNEXPECTED when the measured desired width or height is infinite (an infinite MinWidth or MinHeight with an infinite available size), and succeeds when a finite available size clips it or the size is finite; also for a source-less Image in the live tree, whose infinite minimum size is clipped to the available size.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } }
