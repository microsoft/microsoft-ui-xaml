// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "PrintPreviewRenderCoverageIntegrationTests.h"
#include "PrintPreviewTestHarness.h"
#include "../graphics/GraphicsCoverageTestHelpers.h"

#include <algorithm>
#include <ppltasks.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>
#include <XamlTailored.h>

using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

    using PrintPreview::PrintPreviewHarness;
    using Graphics::ImageLoadState;
    using Graphics::CreateObservedBitmapImage;
    using Graphics::WaitForImageOpened;

    namespace
    {
        const UINT32 c_white = 0xFFFFFFFF;
        const UINT32 c_black = 0xFF000000;
        const UINT32 c_red = 0xFFFF0000;
        const UINT32 c_blue = 0xFF0000FF;
        const UINT32 c_green = 0xFF008000;
        const int c_darkLuma = 96;

        // 10x10 opaque blue PNG.
        const BYTE c_bluePng[] =
        {
            0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x0A,
            0x00, 0x00, 0x00, 0x0A, 0x08, 0x02, 0x00, 0x00, 0x00, 0x02, 0x50, 0x58, 0xEA, 0x00, 0x00, 0x00, 0x11, 0x49, 0x44, 0x41,
            0x54, 0x78, 0xDA, 0x63, 0x60, 0x60, 0xF8, 0x8F, 0x17, 0x8D, 0x4A, 0x63, 0x41, 0x00, 0xF0, 0x83, 0x63, 0x9D, 0xD5, 0xE6,
            0xAB, 0x22, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82
        };

        wsts::IRandomAccessStream^ CreateStream(const BYTE* data, unsigned int size)
        {
            auto stream = ref new wsts::InMemoryRandomAccessStream();
            auto writer = ref new wsts::DataWriter(stream);
            writer->WriteBytes(Platform::ArrayReference<BYTE>(const_cast<BYTE*>(data), size));
            Concurrency::create_task(writer->StoreAsync()).wait();
            writer->DetachStream();
            stream->Seek(0);
            return stream;
        }

        xaml_media::SolidColorBrush^ Solid(UINT32 argb)
        {
            ::Windows::UI::Color color;
            color.A = static_cast<BYTE>(argb >> 24);
            color.R = static_cast<BYTE>(argb >> 16);
            color.G = static_cast<BYTE>(argb >> 8);
            color.B = static_cast<BYTE>(argb);
            return ref new xaml_media::SolidColorBrush(color);
        }

        xaml_controls::Canvas^ CreatePage(double width, double height)
        {
            auto page = ref new xaml_controls::Canvas();
            page->Width = width;
            page->Height = height;
            return page;
        }

        void Place(xaml_controls::Canvas^ page, xaml::UIElement^ element, double x, double y)
        {
            xaml_controls::Canvas::SetLeft(element, x);
            xaml_controls::Canvas::SetTop(element, y);
            page->Children->Append(element);
        }

        // The page is hosted in the window so its images open and its controls are templated and laid out. A page in
        // the live tree is printed in place, at the page origin.
        void HostPage(xaml_controls::Canvas^ page)
        {
            auto host = ref new xaml_controls::Canvas();
            host->Children->Append(page);
            TestServices::WindowHelper->WindowContent = host;
        }

        xaml_controls::Border^ AddBorder(xaml_controls::Canvas^ page, double x, double y, double width, double height, xaml_media::Brush^ background, double opacity)
        {
            auto border = ref new xaml_controls::Border();
            border->Width = width;
            border->Height = height;
            border->Background = background;
            border->Opacity = opacity;
            Place(page, border, x, y);
            return border;
        }

        xaml_shapes::Rectangle^ AddRectangle(xaml_controls::Canvas^ page, double x, double y, double width, double height, xaml_media::Brush^ fill)
        {
            auto rectangle = ref new xaml_shapes::Rectangle();
            rectangle->Width = width;
            rectangle->Height = height;
            rectangle->Fill = fill;
            Place(page, rectangle, x, y);
            return rectangle;
        }

        xaml_media::PathGeometry^ CreateLine(float x0, float y0, float x1, float y1)
        {
            auto segment = ref new xaml_media::LineSegment();
            segment->Point = wf::Point(x1, y1);
            auto figure = ref new xaml_media::PathFigure();
            figure->StartPoint = wf::Point(x0, y0);
            figure->Segments->Append(segment);
            auto geometry = ref new xaml_media::PathGeometry();
            geometry->Figures->Append(figure);
            return geometry;
        }

        xaml_shapes::Path^ AddStrokedPath(xaml_controls::Canvas^ page, double x, double y, xaml_media::Geometry^ data, double width, double height, xaml_media::Stretch stretch, double thickness)
        {
            auto path = ref new xaml_shapes::Path();
            path->Data = data;
            path->Width = width;
            path->Height = height;
            path->Stretch = stretch;
            path->Stroke = Solid(c_black);
            path->StrokeThickness = thickness;
            Place(page, path, x, y);
            return path;
        }

        int Luma(UINT32 argb)
        {
            return (299 * PrintPreview::Red(argb) + 587 * PrintPreview::Green(argb) + 114 * PrintPreview::Blue(argb)) / 1000;
        }

        struct Ink
        {
            int count = 0;
            int right = -1;
        };

        // Dark pixels of the page rect [left, right) x [top, bottom), sampled once per DIP.
        Ink FindInk(PrintPreviewHarness& preview, int left, int top, int right, int bottom)
        {
            Ink ink;
            for (int y = top; y < bottom; ++y)
            {
                for (int x = left; x < right; ++x)
                {
                    UINT32 argb = 0;
                    if (!preview.TryGetPixel(static_cast<float>(x), static_cast<float>(y), &argb))
                    {
                        VERIFY_FAIL(L"Ink rect is outside the preview image.");
                        return ink;
                    }

                    if (Luma(argb) < c_darkLuma)
                    {
                        ++ink.count;
                        ink.right = (std::max)(ink.right, x);
                    }
                }
            }
            LOG_OUTPUT(L"[%d,%d)x[%d,%d): %d dark pixels, rightmost x %d.", left, right, top, bottom, ink.count, ink.right);
            return ink;
        }

        void VerifyChannels(PrintPreviewHarness& preview, const wchar_t* description, float x, float y, int minRed, int maxRed, int minBlue, int maxBlue)
        {
            const UINT32 argb = preview.Pixel(x, y);
            LOG_OUTPUT(L"%s at (%.0f, %.0f): 0x%08X, red in [%d,%d], blue in [%d,%d].", description, x, y, argb, minRed, maxRed, minBlue, maxBlue);
            VERIFY_IS_TRUE(PrintPreview::Red(argb) >= minRed && PrintPreview::Red(argb) <= maxRed);
            VERIFY_IS_TRUE(PrintPreview::Blue(argb) >= minBlue && PrintPreview::Blue(argb) <= maxBlue);
            VERIFY_IS_LESS_THAN_OR_EQUAL(PrintPreview::Green(argb), 8);
            VERIFY_ARE_EQUAL(255, PrintPreview::Channel(argb, 24));
        }

        xaml_media::LinearGradientBrush^ RedToBlue(float endX, xaml_media::GradientSpreadMethod spread)
        {
            auto brush = ref new xaml_media::LinearGradientBrush();
            brush->StartPoint = wf::Point(0.0f, 0.5f);
            brush->EndPoint = wf::Point(endX, 0.5f);
            brush->SpreadMethod = spread;
            auto start = ref new xaml_media::GradientStop();
            start->Color = Microsoft::UI::Colors::Red;
            start->Offset = 0.0;
            auto end = ref new xaml_media::GradientStop();
            end->Color = Microsoft::UI::Colors::Blue;
            end->Offset = 1.0;
            brush->GradientStops->Append(start);
            brush->GradientStops->Append(end);
            return brush;
        }
    }

    bool PrintPreviewRenderCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool PrintPreviewRenderCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void PrintPreviewRenderCoverageIntegrationTests::VerifyPrintPreviewOpacityLayerAndImageBrushClips()
    {
        TestCleanupWrapper cleanup;
        PrintPreviewHarness preview(400.0f, 200.0f);
        auto image = std::make_shared<ImageLoadState>();
        auto pngStream = CreateStream(c_bluePng, sizeof(c_bluePng));

        RunOnUIThread([&]()
        {
            auto page = CreatePage(400, 200);
            AddBorder(page, 0, 0, 100, 100, Solid(c_red), 0.5);
            AddBorder(page, 110, 0, 20, 20, Solid(c_red), 1.0);
            AddBorder(page, 140, 0, 20, 20, Solid(c_red), 0.0);

            auto bitmap = CreateObservedBitmapImage(image);
            bitmap->SetSourceAsync(pngStream);

            // The 10x10 image is letterboxed to x = [50, 150) of the 200x100 border.
            auto letterboxed = ref new xaml_media::ImageBrush();
            letterboxed->ImageSource = bitmap;
            letterboxed->Stretch = xaml_media::Stretch::Uniform;
            AddBorder(page, 0, 100, 200, 100, letterboxed, 1.0);
            // Printed after the letterboxed border, in its letterbox area.
            AddRectangle(page, 5, 105, 20, 20, Solid(c_red));

            // The image fills the 100x100 border, rotated by 45 degrees around the border center.
            auto rotation = ref new xaml_media::RotateTransform();
            rotation->Angle = 45;
            rotation->CenterX = 50;
            rotation->CenterY = 50;
            auto rotated = ref new xaml_media::ImageBrush();
            rotated->ImageSource = bitmap;
            rotated->Stretch = xaml_media::Stretch::Fill;
            rotated->Transform = rotation;
            AddBorder(page, 250, 0, 100, 100, rotated, 1.0);

            HostPage(page);
            preview.AttachOnUIThread(page);
        });

        if (!WaitForImageOpened(image))
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        if (!preview.Preview())
        {
            return;
        }

        LOG_OUTPUT(L"Opacity 0.5 blends red with the white page; 1 draws without a layer; 0 skips the element.");
        const UINT32 halfRed = preview.Pixel(50, 50);
        LOG_OUTPUT(L"Half opaque red at (50, 50): 0x%08X.", halfRed);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(PrintPreview::Red(halfRed), 252);
        VERIFY_IS_TRUE(PrintPreview::Green(halfRed) >= 122 && PrintPreview::Green(halfRed) <= 133);
        VERIFY_IS_TRUE(PrintPreview::Blue(halfRed) >= 122 && PrintPreview::Blue(halfRed) <= 133);
        preview.VerifyColor(L"right of the half opaque border", 105, 50, c_white);
        preview.VerifyColor(L"opaque border", 120, 10, c_red);
        preview.VerifyColor(L"transparent border", 150, 10, c_white);

        LOG_OUTPUT(L"The Uniform brush only fills its letterboxed image rect.");
        preview.VerifyColor(L"letterboxed image center", 100, 150, c_blue);
        preview.VerifyColor(L"letterboxed image left edge", 53, 150, c_blue);
        preview.VerifyColor(L"letterboxed image right edge", 146, 150, c_blue);
        preview.VerifyColor(L"left letterbox", 47, 150, c_white);
        preview.VerifyColor(L"left letterbox below the rectangle", 20, 180, c_white);
        preview.VerifyColor(L"right letterbox", 153, 150, c_white);
        preview.VerifyColor(L"rectangle printed after the letterboxed border", 15, 115, c_red);

        LOG_OUTPUT(L"The rotated brush is clipped to the rotated image square.");
        preview.VerifyColor(L"rotated image center", 300, 50, c_blue);
        preview.VerifyColor(L"rotated image inside its right corner", 340, 50, c_blue);
        preview.VerifyColor(L"border top-left corner outside the rotated image", 253, 3, c_white);
        preview.VerifyColor(L"border bottom-right corner outside the rotated image", 346, 96, c_white);
    }

    void PrintPreviewRenderCoverageIntegrationTests::VerifyPrintPreviewTextClipAndTextBox()
    {
        TestCleanupWrapper cleanup;
        PrintPreviewHarness preview(300.0f, 220.0f);

        RunOnUIThread([&]()
        {
            auto page = CreatePage(300, 220);

            auto clipped = ref new xaml_controls::TextBlock();
            clipped->Width = 60;
            clipped->FontSize = 20;
            clipped->TextWrapping = xaml::TextWrapping::NoWrap;
            clipped->TextTrimming = xaml::TextTrimming::Clip;
            clipped->Foreground = Solid(c_black);
            clipped->Text = L"WWWWWWWWWW";
            Place(page, clipped, 0, 0);

            auto fitting = ref new xaml_controls::TextBlock();
            fitting->FontSize = 20;
            fitting->TextTrimming = xaml::TextTrimming::Clip;
            fitting->Foreground = Solid(c_black);
            fitting->Text = L"W";
            Place(page, fitting, 0, 40);

            const wchar_t* texts[] = { L"WWW", L"" };
            for (int i = 0; i < 2; ++i)
            {
                auto textBox = ref new xaml_controls::TextBox();
                textBox->Width = 200;
                textBox->Height = 60;
                textBox->FontSize = 32;
                textBox->IsTabStop = false;
                textBox->Background = Solid(0x00FFFFFF);
                textBox->BorderThickness = xaml::ThicknessHelper::FromUniformLength(0);
                textBox->Foreground = Solid(c_black);
                textBox->Text = ref new Platform::String(texts[i]);
                Place(page, textBox, 0, 80 + i * 70);
            }

            HostPage(page);
            preview.AttachOnUIThread(page);
        });
        TestServices::WindowHelper->WaitForIdle();

        if (!preview.Preview())
        {
            return;
        }

        LOG_OUTPUT(L"Clipped text has ink up to, but not past, the 60 px TextBlock width.");
        const Ink clippedInk = FindInk(preview, 0, 0, 62, 30);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(clippedInk.count, 20);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(clippedInk.right, 45);
        VERIFY_IS_LESS_THAN(clippedInk.right, 61);
        VERIFY_ARE_EQUAL(0, FindInk(preview, 62, 0, 300, 30).count);

        LOG_OUTPUT(L"Text that fits is drawn without being cut.");
        const Ink fittingInk = FindInk(preview, 0, 40, 40, 70);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(fittingInk.count, 10);
        VERIFY_IS_GREATER_THAN_OR_EQUAL(fittingInk.right, 12);
        VERIFY_IS_LESS_THAN(fittingInk.right, 30);
        VERIFY_ARE_EQUAL(0, FindInk(preview, 40, 40, 300, 70).count);

        LOG_OUTPUT(L"The TextBox text is printed inside the TextBox; an empty TextBox prints no ink.");
        VERIFY_IS_GREATER_THAN_OR_EQUAL(FindInk(preview, 0, 80, 200, 140).count, 20);
        VERIFY_ARE_EQUAL(0, FindInk(preview, 200, 80, 300, 220).count);
        VERIFY_ARE_EQUAL(0, FindInk(preview, 0, 150, 200, 210).count);
    }

    void PrintPreviewRenderCoverageIntegrationTests::VerifyPrintPreviewTransformedAndEmptyGeometries()
    {
        TestCleanupWrapper cleanup;
        PrintPreviewHarness preview(200.0f, 100.0f);

        RunOnUIThread([&]()
        {
            auto page = CreatePage(200, 100);

            // A 10x10 rectangle translated by (20, 10) through Geometry.Transform.
            auto translate = ref new xaml_media::TranslateTransform();
            translate->X = 20;
            translate->Y = 10;
            auto rectangle = ref new xaml_media::RectangleGeometry();
            rectangle->Rect = wf::Rect(0, 0, 10, 10);
            rectangle->Transform = translate;
            auto translated = ref new xaml_shapes::Path();
            translated->Data = rectangle;
            translated->Width = 40;
            translated->Height = 30;
            translated->Fill = Solid(c_black);
            Place(page, translated, 0, 0);

            // Stretched diagonals whose width or height equals the stroke thickness.
            AddStrokedPath(page, 50, 0, CreateLine(0, 0, 10, 10), 4, 20, xaml_media::Stretch::Fill, 4);
            AddStrokedPath(page, 70, 0, CreateLine(0, 0, 10, 10), 20, 4, xaml_media::Stretch::Fill, 4);

            // Already the stretched size: Fill must print like None.
            AddStrokedPath(page, 100, 0, CreateLine(1, 1, 11, 11), 12, 12, xaml_media::Stretch::Fill, 2);
            AddStrokedPath(page, 120, 0, CreateLine(1, 1, 11, 11), 12, 12, xaml_media::Stretch::None, 2);

            auto emptyGeometry = ref new xaml_media::PathGeometry();
            emptyGeometry->Figures = ref new xaml_media::PathFigureCollection();
            auto empty = AddStrokedPath(page, 140, 0, emptyGeometry, 50, 50, xaml_media::Stretch::None, 4);
            empty->Fill = Solid(c_red);
            empty->Stroke = Solid(c_blue);
            AddRectangle(page, 140, 60, 20, 20, Solid(c_red));

            HostPage(page);
            preview.AttachOnUIThread(page);
        });
        TestServices::WindowHelper->WaitForIdle();

        if (!preview.Preview())
        {
            return;
        }

        LOG_OUTPUT(L"The translated rectangle covers [20,30)x[10,20) only.");
        preview.VerifyColor(L"translated rectangle", 25, 15, c_black);
        preview.VerifyColor(L"untranslated position", 5, 5, c_white);
        preview.VerifyColor(L"right of the translated rectangle", 35, 15, c_white);
        preview.VerifyColor(L"below the translated rectangle", 25, 25, c_white);

        LOG_OUTPUT(L"Width == thickness: the line maps to (2,2)-(6,18); height == thickness: (2,2)-(18,6).");
        preview.VerifyColor(L"narrow stretched line", 54, 10, c_black);
        preview.VerifyColor(L"right of the narrow line", 62, 10, c_white);
        preview.VerifyColor(L"flat stretched line", 80, 4, c_black);
        preview.VerifyColor(L"below the flat line", 80, 12, c_white);

        LOG_OUTPUT(L"Stretch=Fill of a geometry already at its stretched size prints like Stretch=None.");
        preview.VerifyColor(L"filled line", 106, 6, c_black);
        preview.VerifyColor(L"off the filled line", 110, 2, c_white);
        for (int y = 0; y < 12; ++y)
        {
            for (int x = 0; x < 12; ++x)
            {
                const UINT32 stretched = preview.Pixel(static_cast<float>(100 + x), static_cast<float>(y));
                const UINT32 natural = preview.Pixel(static_cast<float>(120 + x), static_cast<float>(y));
                if (!PrintPreview::IsNearColor(stretched, natural, 2))
                {
                    LOG_OUTPUT(L"(%d, %d): Fill 0x%08X, None 0x%08X.", x, y, stretched, natural);
                    VERIFY_FAIL(L"Stretch=Fill and Stretch=None print differently.");
                }
            }
        }

        LOG_OUTPUT(L"An empty path prints nothing and does not affect later content.");
        preview.VerifyColor(L"empty path center", 165, 25, c_white);
        preview.VerifyColor(L"empty path corner", 141, 1, c_white);
        preview.VerifyColor(L"rectangle after the empty path", 150, 70, c_red);
    }

    void PrintPreviewRenderCoverageIntegrationTests::VerifyPrintPreviewLinearGradientSpreadMethods()
    {
        TestCleanupWrapper cleanup;
        PrintPreviewHarness preview(200.0f, 120.0f);

        RunOnUIThread([&]()
        {
            auto page = CreatePage(200, 120);

            // Red at x = 0 to blue at x = 50, then each spread method.
            AddRectangle(page, 0, 0, 100, 20, RedToBlue(0.5f, xaml_media::GradientSpreadMethod::Pad));
            AddRectangle(page, 0, 20, 100, 20, RedToBlue(0.5f, xaml_media::GradientSpreadMethod::Repeat));
            AddRectangle(page, 0, 40, 100, 20, RedToBlue(0.5f, xaml_media::GradientSpreadMethod::Reflect));

            // Red at x = 0 to blue at x = 100, moved right by 50 px.
            auto shifted = RedToBlue(1.0f, xaml_media::GradientSpreadMethod::Pad);
            auto translate = ref new xaml_media::TranslateTransform();
            translate->X = 50;
            shifted->Transform = translate;
            AddRectangle(page, 0, 60, 100, 20, shifted);

            AddRectangle(page, 0, 80, 200, 40, Solid(c_green));
            AddRectangle(page, 0, 80, 100, 20, ref new xaml_media::LinearGradientBrush());
            auto emptyStops = ref new xaml_media::LinearGradientBrush();
            emptyStops->GradientStops->Clear();
            AddRectangle(page, 0, 100, 100, 20, emptyStops);

            HostPage(page);
            preview.AttachOnUIThread(page);
        });
        TestServices::WindowHelper->WaitForIdle();

        if (!preview.Preview())
        {
            return;
        }

        LOG_OUTPUT(L"Halfway (t = 0.5) every spread method shows the red/blue mix.");
        VerifyChannels(preview, L"Pad halfway", 25, 10, 95, 160, 95, 160);
        VerifyChannels(preview, L"Repeat halfway", 25, 30, 95, 160, 95, 160);
        VerifyChannels(preview, L"Reflect halfway", 25, 50, 95, 160, 95, 160);

        LOG_OUTPUT(L"Past the end (t = 1.1): Pad stays blue, Repeat restarts near red, Reflect turns back near blue.");
        VerifyChannels(preview, L"Pad past the end", 55, 10, 0, 8, 247, 255);
        VerifyChannels(preview, L"Pad far past the end", 95, 10, 0, 8, 247, 255);
        VerifyChannels(preview, L"Repeat past the end", 55, 30, 195, 250, 5, 60);
        VerifyChannels(preview, L"Reflect past the end", 55, 50, 5, 60, 195, 250);

        LOG_OUTPUT(L"The translated gradient pads red before x = 50 and is a quarter of the way to blue at x = 75.");
        VerifyChannels(preview, L"translated gradient before its start", 25, 70, 247, 255, 0, 8);
        VerifyChannels(preview, L"translated gradient at t = 0.25", 75, 70, 165, 215, 40, 90);

        LOG_OUTPUT(L"Gradients without stops fill transparently.");
        preview.VerifyColor(L"gradient that never had stops", 50, 90, c_green);
        preview.VerifyColor(L"gradient with an empty stop collection", 50, 110, c_green);
        preview.VerifyColor(L"green background", 150, 90, c_green);
    }

    // The SVG is 100x100 and the filled Rectangle is 100x100 at the page origin, so the printed SVG bitmap maps 1:1
    // onto the Rectangle.
    void PrintPreviewRenderCoverageIntegrationTests::VerifyPrintPreviewSvgImageBrushAtNaturalSize()
    {
        TestCleanupWrapper cleanup;
        PrintPreviewHarness preview(240.0f, 120.0f);

        const char svgText[] =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"100\" height=\"100\" viewBox=\"0 0 100 100\">"
            "<rect x=\"0\" y=\"0\" width=\"100\" height=\"100\" fill=\"#008000\"/></svg>";
        auto svgStream = CreateStream(reinterpret_cast<const BYTE*>(svgText), static_cast<unsigned int>(sizeof(svgText) - 1));

        struct SvgLoadState
        {
            std::shared_ptr<Event> done = std::make_shared<Event>();
            std::atomic<bool> opened{ false };
            std::atomic<bool> failed{ false };
        };
        auto state = std::make_shared<SvgLoadState>();

        RunOnUIThread([&]()
        {
            auto page = CreatePage(240, 120);

            auto svg = ref new xaml_imaging::SvgImageSource();
            svg->Opened += ref new wf::TypedEventHandler<xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceOpenedEventArgs^>(
                [state](xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceOpenedEventArgs^)
                {
                    state->opened = true;
                    state->done->Set();
                });
            svg->OpenFailed += ref new wf::TypedEventHandler<xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceFailedEventArgs^>(
                [state](xaml_imaging::SvgImageSource^, xaml_imaging::SvgImageSourceFailedEventArgs^ args)
                {
                    LOG_OUTPUT(L"SvgImageSource.OpenFailed: status %d", static_cast<int>(args->Status));
                    state->failed = true;
                    state->done->Set();
                });
            svg->SetSourceAsync(svgStream);

            auto brush = ref new xaml_media::ImageBrush();
            brush->ImageSource = svg;
            brush->Stretch = xaml_media::Stretch::Fill;
            AddRectangle(page, 0, 0, 100, 100, brush);
            // Printed after the SVG-filled rectangle.
            AddRectangle(page, 120, 0, 40, 40, Solid(c_red));

            HostPage(page);
            preview.AttachOnUIThread(page);
        });

        state->done->WaitForDefault();
        LOG_OUTPUT(L"SVG opened: %d, failed: %d.", state->opened.load() ? 1 : 0, state->failed.load() ? 1 : 0);
        VERIFY_IS_FALSE(state->failed.load());
        VERIFY_IS_TRUE(state->opened.load());
        if (!state->opened.load())
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        if (!preview.Preview())
        {
            return;
        }

        LOG_OUTPUT(L"The Rectangle shows the SVG's green, and nothing outside it.");
        preview.VerifyColor(L"rectangle center", 50, 50, c_green);
        preview.VerifyColor(L"rectangle near the top-left corner", 5, 5, c_green);
        preview.VerifyColor(L"rectangle near the top-right corner", 95, 5, c_green);
        preview.VerifyColor(L"rectangle near the bottom-left corner", 5, 95, c_green);
        preview.VerifyColor(L"rectangle near the bottom-right corner", 95, 95, c_green);
        preview.VerifyColor(L"right of the rectangle", 110, 50, c_white);
        preview.VerifyColor(L"below the rectangle", 50, 110, c_white);
        preview.VerifyColor(L"rectangle printed after the SVG fill", 140, 20, c_red);
    }

    // A red 100x100 Border clipped to its top-left 40x40 corner; a red StackPanel with Width=100 arranged in a 50 wide
    // Border, so its layout clip ends at x = 170; and a Border filled with an ImageBrush scaled to zero width, next to
    // a Border filled with an unscaled ImageBrush of the same blue image. A blue rectangle is printed after each of the
    // first three, inside the clipped Border's area, right of the layout clip and below the zero-width brush's Border.
    void PrintPreviewRenderCoverageIntegrationTests::VerifyPrintPreviewElementClipLayoutClipAndDegenerateBrushClip()
    {
        TestCleanupWrapper cleanup;
        PrintPreviewHarness preview(300.0f, 120.0f);
        auto image = std::make_shared<ImageLoadState>();
        auto pngStream = CreateStream(c_bluePng, sizeof(c_bluePng));

        RunOnUIThread([&]()
        {
            auto page = CreatePage(300, 120);

            auto clipped = AddBorder(page, 0, 0, 100, 100, Solid(c_red), 1.0);
            auto clip = ref new xaml_media::RectangleGeometry();
            clip->Rect = wf::Rect(0, 0, 40, 40);
            clipped->Clip = clip;
            AddRectangle(page, 60, 50, 20, 20, Solid(c_blue));

            auto panel = ref new xaml_controls::StackPanel();
            panel->Width = 100;
            panel->Height = 50;
            panel->Background = Solid(c_red);
            AddBorder(page, 120, 0, 50, 50, nullptr, 1.0)->Child = panel;
            AddRectangle(page, 180, 10, 20, 20, Solid(c_blue));

            auto bitmap = CreateObservedBitmapImage(image);
            bitmap->SetSourceAsync(pngStream);
            auto zeroWidth = ref new xaml_media::ScaleTransform();
            zeroWidth->ScaleX = 0;
            auto brush = ref new xaml_media::ImageBrush();
            brush->ImageSource = bitmap;
            brush->Transform = zeroWidth;
            AddBorder(page, 220, 0, 60, 60, brush, 1.0);
            AddRectangle(page, 240, 70, 20, 20, Solid(c_blue));

            auto unscaledBrush = ref new xaml_media::ImageBrush();
            unscaledBrush->ImageSource = bitmap;
            AddBorder(page, 120, 70, 40, 40, unscaledBrush, 1.0);

            HostPage(page);
            preview.AttachOnUIThread(page);
        });

        if (!WaitForImageOpened(image))
        {
            return;
        }
        TestServices::WindowHelper->WaitForIdle();

        if (!preview.Preview())
        {
            return;
        }

        LOG_OUTPUT(L"UIElement.Clip keeps only the top-left 40x40 of the Border.");
        preview.VerifyColor(L"inside the clip", 20, 20, c_red);
        preview.VerifyColor(L"right of the clip", 60, 20, c_white);
        preview.VerifyColor(L"below the clip", 20, 60, c_white);
        preview.VerifyColor(L"rectangle printed after the clipped Border", 70, 60, c_blue);

        LOG_OUTPUT(L"The StackPanel is clipped to its 50 wide layout slot.");
        preview.VerifyColor(L"inside the layout slot", 165, 25, c_red);
        preview.VerifyColor(L"right of the layout slot", 175, 25, c_white);
        preview.VerifyColor(L"rectangle printed after the layout-clipped panel", 190, 20, c_blue);

        LOG_OUTPUT(L"The zero-width brush prints nothing, while the same image prints through an unscaled brush.");
        preview.VerifyColor(L"unscaled brush Border center", 140, 90, c_blue);
        preview.VerifyColor(L"zero-width brush Border center", 250, 30, c_white);
        preview.VerifyColor(L"zero-width brush Border left edge", 222, 30, c_white);
        preview.VerifyColor(L"rectangle printed after the zero-width brush", 250, 80, c_blue);
    }

} } } } } }
