// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    class PropertyDefaultValueIntegrationTests : public WEX::TestClass<PropertyDefaultValueIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PropertyDefaultValueIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(MetadataDefaultsForEnumTypedCoreProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates DependencyProperty.GetMetadata default values of enum-typed core properties (transition edge, tile brush alignment and stretch, text alignment and wrapping, image/viewbox stretch, gradient interpolation and mapping mode, symbol) against their documented defaults and the values of fresh instances.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MetadataDefaultsForNumericAndBooleanCoreProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates DependencyProperty.GetMetadata default values of numeric, boolean and Size-typed core properties (easing function parameters, entrance staggering, arc segment size) against their documented defaults and the values of fresh instances.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MetadataDefaultsDependOnRequestedOwnerType)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that UIElement.IsTabStop and Shape.Stretch metadata defaults depend on the type passed to GetMetadata (UserControl/Button/Border; Ellipse/Rectangle/Path/Line) and match fresh instances of those types.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IsTabStopDefaultIsFalseForTypesDerivedFromUserControl)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the UIElement.IsTabStop default is false, like a fresh UserControl, for Page and for custom types that derive from UserControl or Page: GetMetadata returns false and ClearValue on a Page restores false. Custom Control-derived types keep true. Covers GitHub #9939.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MetadataDefaultsForInheritedTypographyAttachedProperties)
            TEST_METHOD_PROPERTY(L"Description", L"Validates GetMetadata default values of inherited Typography attached properties and that a TextBlock reports the same values when nothing is set.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MetadataDefaultsForItemChromeFollowRoundedChromeFeature)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that ListViewItemPresenter/GridViewItemPresenter chrome metadata defaults (selection indicator, disabled opacity, selected border thickness) use the rounded-chrome values when rounded chrome is forced and the classic values when it is denied.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MetadataDefaultsForCalendarViewFonts)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the GetMetadata defaults of the CalendarView font sizes and of TodayFontWeight are the values of a fresh instance, and that ClearValue gives them back.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(MetadataDefaultForTypeNamePropertyIsEmpty)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that the GetMetadata default of the TypeName-typed Frame.SourcePageType property is not a type (empty name) and that a fresh Frame reports an empty SourcePageType.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(FailedBindingOnDurationTargetDropsLocalValue)
            TEST_METHOD_PROPERTY(L"Description", L"Validates that a binding without FallbackValue whose source value cannot be converted replaces the local Timeline.Duration value with the Automatic zero-length duration that a fresh Timeline reports, and that the binding becomes the local value.")
        END_TEST_METHOD()
    };

} } } } } }
