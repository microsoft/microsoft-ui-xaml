// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>
#include <CustomMetadataRegistrar.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

class ThemeTransitionTests : public WEX::TestClass<ThemeTransitionTests>
{
public:
    BEGIN_TEST_CLASS(ThemeTransitionTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")

        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"1d91ef47-c885-45e2-a578-7aaf1a1b1296;df11dd90-2e1d-45ff-93cb-cd6c0b87e24d;d04573b8-e899-4822-bb72-9f4743c89d36")
        TEST_CLASS_PROPERTY(L"VelocityTestPass:OneCoreStrict", L"Desktop")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_SETUP(TestSetup)

    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(ValidateStaggeringWorks)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateStaggeredEntranceVisibilityTiming)
        TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateItemsControlTransitionTimingHelper)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateItemsControlDeleteTransitionStoryboards)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateItemsControlMixedTransitionStoryboards)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateItemsControlLocalTransitionStoryboards)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateItemsControlAddTransitionStoryboards)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateItemsControlStandaloneRepositionStoryboards)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateSlideThemeTransitionEffect)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateNavigationThemeTransitionWorksWhenNotPresent)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateEntranceNavigationThemeTransition)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateSlideNavigationThemeTransition)
        TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateDrillInNavigationThemeTransition)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateCommonNavigationThemeTransition)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateContinuumNavigationThemeTransition)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateSuppressNavigationThemeTransition)
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(EdgeUIThemeTransition)
        TEST_METHOD_PROPERTY(L"Description", L"Tests the EdgeUIThemeTransition using multiple Edge properties.")
        TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(PaneThemeTransition)
        TEST_METHOD_PROPERTY(L"Description", L"Tests the PaneThemeTransition using multiple Edge properties.")
        TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ContentThemeTransition)
        TEST_METHOD_PROPERTY(L"Description", L"Tests the ContentThemeTransition using multiple horizontal/vertical offsets.")
        TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_METHOD_PROPERTY(L"HasAssociatedMasterFile", L"True")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateContentOverride)
        TEST_METHOD_PROPERTY(L"Description", L"Validate Frame's content theme will override the page default")
        TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateEdgeUIThemeTransitionStoryboards)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the EdgeUIThemeTransition storyboards for every Edge and for the Load, Unload, Layout and Reparent triggers.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidatePaneThemeTransitionStoryboards)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the PaneThemeTransition storyboards for every Edge and for the Load, Unload, Layout and Reparent triggers.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidatePopupThemeTransitionStoryboards)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the PopupThemeTransition storyboards for the Load, Unload, Layout and Reparent triggers.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateMenuPopupThemeTransitionStoryboards)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the MenuPopupThemeTransition (created from markup) storyboards for both directions, with a templated MenuFlyoutPresenterBorder part and without one.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidatePickerFlyoutThemeTransitionStoryboards)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the PickerFlyoutThemeTransition (created from markup) clip storyboards for offsets inside, at and beyond the maximum offsets.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateInputPaneThemeTransitionStoryboards)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the InputPaneThemeTransition (created from markup) layout storyboard and transition parent.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateAddDeleteThemeTransitionOutsideItemsControl)
        TEST_METHOD_PROPERTY(L"Description", L"Validates AddDeleteThemeTransition storyboards and transition parents for an element that isn't in an ItemsControl.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateGridViewPortalAddDeleteThemeTransitionStoryboards)
        TEST_METHOD_PROPERTY(L"Description", L"Validates the AddDeleteThemeTransition portal storyboards of a GridView item that moves to another row or column after a single delete or insert, with the distance taken from the ItemsWrapGrid clip.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(CanReshowContentPresenterContentWhileItIsUnloading)
        TEST_METHOD_PROPERTY(L"Description", L"A ContentPresenter that rebuilds its child (e.g. ContentTemplate set to null again) while its UIElement content has an unload transition must keep showing the content instead of failing with E_INVALIDARG (#11047).")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(TemplatelessContentControlRemovesOldContentAfterUnloadTransition)
        TEST_METHOD_PROPERTY(L"Description", L"A templateless ContentControl whose old UIElement content plays an unload transition keeps that content as an unloading child until the transition ends, then removes it (parent cleared, Unloaded raised once) and keeps the new content.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(TemplatelessContentControlUnregistersOldContentNameAfterUnloadTransition)
        TEST_METHOD_PROPERTY(L"Description", L"A templateless ContentControl loaded from markup keeps its replaced, named UIElement content resolvable by FindName in the markup namescope while the content plays its unload transition and not after the transition removed it; once the control is removed from the tree its new content can't be added to another panel while the control is referenced, and can be once the control is released.")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(ValidateInputPaneThemeTransitionPropertyAccess)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that an InputPaneThemeTransition created from markup returns the default and then the set value of an attached property that targets DependencyObject, and that reading a FrameworkElement property from it fails with E_UNEXPECTED.")
    END_TEST_METHOD()
private:
    void TestThemeTransitionXaml(Platform::String^ path);

    inline Platform::String^ GetResourcesPath() const;
};

} } } } } }
