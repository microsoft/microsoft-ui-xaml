// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace PropertySystem {

    class CoreImportsCoverageIntegrationTests : public WEX::TestClass<CoreImportsCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CoreImportsCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyConvertValueParsesPointAndRectFromString)
            TEST_METHOD_PROPERTY(L"Description", L"XamlBindingHelper.ConvertValue parses Point and Rect text into exact field values (whitespace tolerated, zero size accepted) and rejects malformed text and negative widths or heights with E_INVALIDARG.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyClearValueRejectsReadOnlyDependencyProperty)
            TEST_METHOD_PROPERTY(L"Description", L"ClearValue on a read-only dependency property fails with E_INVALIDARG and leaves the element's values unchanged, while ClearValue on a writable property removes its local value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPageWithSwapChainBackgroundPanelRejectsUnsupportedProperties)
            TEST_METHOD_PROPERTY(L"Description", L"A Page whose content is a SwapChainBackgroundPanel clears and rejects unsupported rendering and layout properties, keeps supported ones, and refuses a non-root parent: each of the 13 unsupported properties (rendering, size, Margin, Background) set before the panel becomes content makes that assignment fail and is cleared; a Page with ordinary content accepts the same Opacity and Margin values and a non-root parent.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyBaseUriAndRelativeUriPropertyResolution)
            TEST_METHOD_PROPERTY(L"Description", L"An element loaded with Application.LoadComponent reports the component URI as BaseUri, a code-created element reports none, and a relative Uri property value is resolved against the application base URI when read.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyConvertValueRejectsTypesWithoutStringConversion)
            TEST_METHOD_PROPERTY(L"Description", L"XamlBindingHelper.ConvertValue from text to WinRT runtime classes that XAML cannot create from a string (PropertySet, Calendar) fails with E_INVALIDARG, while the same call for a Uri target in the same turn succeeds with the parsed value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyInvalidStructValuesStyleSettersAndTimerRegistrations)
            TEST_METHOD_PROPERTY(L"Description", L"Markup with a negative CornerRadius or Size and GridLength values with a negative pixel value or an undefined unit type are rejected; a Border Style with a setter for Control.Background applies without setting a background; removing a DispatcherTimer.Tick handler with another timer's token and then with its own token succeeds.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyObjectKeyFrameWithoutValueOnValueTypedTargets)
            TEST_METHOD_PROPERTY(L"Description", L"Storyboards (one per target) whose ObjectAnimationUsingKeyFrames key frame has no Value and targets one of two enum properties or a Color property begin and stop without throwing, SkipToFill fails with E_NER_ARGUMENT_EXCEPTION for each, and the properties keep their previous values.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyNestedComponentUidLookupValues)
            TEST_METHOD_PROPERTY(L"Description", L"Application.LoadComponent of markup with x:Uid elements succeeds as a nested component inside a component folder, and fails with E_XAMLPARSEFAILED when the same markup is addressed with an empty first path segment.")
        END_TEST_METHOD()
    };

} } } } } }
