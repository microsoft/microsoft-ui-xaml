// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace PropertySystem {

    class ValueBoxerCoverageIntegrationTests : public WEX::TestClass<ValueBoxerCoverageIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ValueBoxerCoverageIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyNullableCustomPropertiesReadMarkupText)
            TEST_METHOD_PROPERTY(L"Description", L"For each nullable (IReference) custom dependency property of a custom control, a value set as XAML attribute text is kept as text and converted to the property's value type when read (Boolean, Int32, Int64, Single, TimeSpan, Point, Size, Rect, Color, Duration, CornerRadius, Thickness, GridLength, KeyTime, RepeatBehavior, Visibility); FontWeight text is rejected; a GridLength property set from markup reads back the parsed value.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyCustomPropertiesUnboxNullAndOtherStoredValues)
            TEST_METHOD_PROPERTY(L"Description", L"Custom attached properties of value types (including TextRange) invoke their changed callback when a value is replaced by null; values stored through XamlBindingHelper.SetPropertyFrom* on custom Duration, RepeatBehavior, KeyTime and FontFamily properties read back converted, while a number on a FontWeight property and an Int32 on a DateTime property fail to read; a TextRange property reads its default.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyObjectKeyFrameValuesOnNullableCustomProperties)
            TEST_METHOD_PROPERTY(L"Description", L"An object key frame whose value is a XAML-created object (Boolean, Double, Int32, GridLength, FontWeight, theme resource) animates a nullable custom property, and the animated value is read back through GetValue.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyConvertValueResultsForCoreCreatedValues)
            TEST_METHOD_PROPERTY(L"Description", L"XamlBindingHelper.ConvertValue converts text to Boolean, FontWeight, Duration, CornerRadius, KeyTime and RepeatBehavior values with the parsed fields, and a ControlTemplate accepts an empty TargetType.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyMarkupTextEdgeCasesAndUnresolvedDefaultStyleKey)
            TEST_METHOD_PROPERTY(L"Description", L"An escaped empty markup-extension attribute ('{}') yields empty text, inner text split by a comment is joined, deferred (x:Load) items inside non-element collections load, and a control whose DefaultStyleKey type name has an assembly part without a version fails to enter the tree without terminating the process.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifySingularAndEdgeOnTransformsInHitTesting)
            TEST_METHOD_PROPERTY(L"Description", L"A MatrixTransform whose determinant underflows reports no inverse, and hit testing under a flattened (ScaleZ 0), an edge-on (RotationY 90) 3-D transform and a degenerate Matrix3DProjection completes without error.")
        END_TEST_METHOD()
    };

} } } } } }
