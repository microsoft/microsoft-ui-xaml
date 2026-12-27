// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

class PrintPreviewRenderCoverageIntegrationTests : public WEX::TestClass<PrintPreviewRenderCoverageIntegrationTests>
{
public:
    BEGIN_TEST_CLASS(PrintPreviewRenderCoverageIntegrationTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"HelixWorkItemCreation", L"CreateWorkItemPerTestClass")
        TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"1d91ef47-c885-45e2-a578-7aaf1a1b1296;df11dd90-2e1d-45ff-93cb-cd6c0b87e24d")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(VerifyPrintPreviewOpacityLayerAndImageBrushClips)
        TEST_METHOD_PROPERTY(L"Description", L"Print preview applies element opacity (0, 0.5, 1) and clips letterboxed and rotated ImageBrush fills without clipping later siblings.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()


    BEGIN_TEST_METHOD(VerifyPrintPreviewTextClipAndTextBox)
        TEST_METHOD_PROPERTY(L"Description", L"Print preview clips TextTrimming=Clip text at the TextBlock width, draws fitting text fully and prints TextBox text.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPrintPreviewTransformedAndEmptyGeometries)
        TEST_METHOD_PROPERTY(L"Description", L"Print preview honors a translated Geometry.Transform, stretches paths whose size equals the stroke thickness, and prints nothing for an empty path.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPrintPreviewLinearGradientSpreadMethods)
        TEST_METHOD_PROPERTY(L"Description", L"Print preview renders LinearGradientBrush Pad, Repeat and Reflect spread, the brush Transform, and gradients without stops as transparent.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPrintPreviewSvgImageBrushAtNaturalSize)
        TEST_METHOD_PROPERTY(L"Description", L"Print preview fills a Rectangle at the page origin with an SvgImageSource ImageBrush whose SVG has the Rectangle's size, and still prints the content after it.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()

    BEGIN_TEST_METHOD(VerifyPrintPreviewElementClipLayoutClipAndDegenerateBrushClip)
        TEST_METHOD_PROPERTY(L"Description", L"Print preview clips an element to its UIElement.Clip and a panel arranged smaller than its Width to its layout slot, prints nothing for an ImageBrush scaled to zero width, and prints the content after each of them unclipped.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD()
};

} } } } } }
