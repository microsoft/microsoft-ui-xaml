// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "BrushFamilyCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include "../CoverageScenarioSharedHelpers.h"
#include "CustomBrushes.h"
#include "FileLoader.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <GuardedUIThreadHelpers.h>
#include <PrivateOverridesCompositionBrush.h>
#include <Microsoft.UI.Xaml.media.dxinterop.h>
#include <collection.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Animation;
using namespace Microsoft::UI::Xaml::Media::Media3D;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

// TileBrush subclass defined by an application. Only the core CTileBrush activator creates it.
ref class BrushFamilyTileBrush sealed : public TileBrush
{
public:
    BrushFamilyTileBrush() {}
};

namespace abi_comp = ::ABI::Microsoft::UI::Composition;
namespace abi_media = ::ABI::Microsoft::UI::Xaml::Media;
using ::Microsoft::WRL::ComPtr;

namespace
{
    const double c_pi = 3.14159265358979323846;

    using Common::Guarded::RunOnUIThread;
    using Common::Guarded::WaitForConditionOnUIThread;

    const uint32_t c_argbRed = 0xFFFF0000;
    const uint32_t c_argbPurple = 0xFF800080;

    // Opaque ARGB color on the line from red (t = 0) to blue (t = 1); t outside [0, 1] is padded.
    uint32_t RedToBlueAt(double t)
    {
        t = (std::min)(1.0, (std::max)(0.0, t));
        const uint32_t red = static_cast<uint32_t>(std::lround(255.0 * (1.0 - t)));
        const uint32_t blue = static_cast<uint32_t>(std::lround(255.0 * t));
        return 0xFF000000 | (red << 16) | blue;
    }

    GradientStopCollection^ MakeRedToBlueStops()
    {
        auto red = ref new GradientStop();
        red->Color = Microsoft::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0x00, 0x00);
        red->Offset = 0.0;
        auto blue = ref new GradientStop();
        blue->Color = Microsoft::UI::ColorHelper::FromArgb(0xFF, 0x00, 0x00, 0xFF);
        blue->Offset = 1.0;
        auto stops = ref new GradientStopCollection();
        stops->Append(red);
        stops->Append(blue);
        return stops;
    }

    SolidColorBrush^ MakeSolidBrush(unsigned char r, unsigned char g, unsigned char b)
    {
        return ref new SolidColorBrush(Microsoft::UI::ColorHelper::FromArgb(0xFF, r, g, b));
    }

    Border^ MakeBorder(Brush^ background, double size)
    {
        auto border = ref new Border();
        border->Width = size;
        border->Height = size;
        border->Background = background;
        return border;
    }

    // The brushes in the collection are exactly expected, in order, by identity, through GetAt, IndexOf and iteration.
    void VerifyBrushOrder(BrushCollection^ brushes, const std::vector<Brush^>& expected)
    {
        VERIFY_ARE_EQUAL(static_cast<unsigned int>(expected.size()), brushes->Size);
        if (brushes->Size != expected.size())
        {
            return;
        }

        unsigned int iterated = 0;
        for (Brush^ brush : brushes)
        {
            VERIFY_IS_TRUE(iterated < expected.size());
            if (iterated < expected.size())
            {
                VERIFY_IS_TRUE(ControlHelper::AreSameObject(expected[iterated], brush));
            }
            ++iterated;
        }
        VERIFY_ARE_EQUAL(static_cast<unsigned int>(expected.size()), iterated);

        for (unsigned int i = 0; i < expected.size(); ++i)
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(expected[i], brushes->GetAt(i)));
            unsigned int index = 0;
            VERIFY_IS_TRUE(brushes->IndexOf(expected[i], &index));
            VERIFY_ARE_EQUAL(i, index);
        }
    }

    void VerifySolidColor(Brush^ brush, unsigned char r, unsigned char g, unsigned char b)
    {
        auto solid = dynamic_cast<SolidColorBrush^>(brush);
        VERIFY_IS_NOT_NULL(solid);
        if (solid != nullptr)
        {
            VERIFY_ARE_EQUAL(0xFF, solid->Color.A);
            VERIFY_ARE_EQUAL(r, solid->Color.R);
            VERIFY_ARE_EQUAL(g, solid->Color.G);
            VERIFY_ARE_EQUAL(b, solid->Color.B);
        }
    }

    ComPtr<abi_comp::ICompositionBrush> AsAbiCompositionBrush(Platform::Object^ brush)
    {
        ComPtr<abi_comp::ICompositionBrush> abiBrush;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(brush)->QueryInterface(IID_PPV_ARGS(&abiBrush)));
        return abiBrush;
    }

}

bool BrushFamilyCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool BrushFamilyCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool BrushFamilyCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void BrushFamilyCoverageIntegrationTests::VerifyLinearGradientBrushAngleFactorySetsEndPointFromAngle()
{
    TestCleanupWrapper cleanup;

    // The end point of the brush for each angle in degrees; negative angles and angles of more than a full turn
    // are valid and wrap.
    const double angles[] = { 0.0, 22.5, 30.0, 45.0, 90.0, 135.0, 180.0, 270.0, 360.0, 450.0, -90.0, -45.0 };

    std::vector<LinearGradientBrush^> brushes;
    std::vector<GradientStopCollection^> stopCollections;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            brushes.clear();
            stopCollections.clear();
        });
    });

    RunOnUIThread([&]()
    {
        for (const double angle : angles)
        {
            auto stops = MakeRedToBlueStops();
            stopCollections.push_back(stops);
            brushes.push_back(ref new LinearGradientBrush(stops, angle));
        }
    });

    VERIFY_ARE_EQUAL(ARRAYSIZE(angles), brushes.size());
    if (brushes.size() != ARRAYSIZE(angles))
    {
        return;
    }

    RunOnUIThread([&]()
    {
        for (size_t i = 0; i < ARRAYSIZE(angles); ++i)
        {
            const double radians = angles[i] * c_pi / 180.0;
            LOG_OUTPUT(L"Angle %.1f degrees", angles[i]);
            auto brush = brushes[i];

            // The stop collection that was passed in is the brush's collection and keeps its stops.
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(stopCollections[i], brush->GradientStops));
            VERIFY_ARE_EQUAL(2u, brush->GradientStops->Size);
            VERIFY_ARE_EQUAL(0.0, brush->GradientStops->GetAt(0)->Offset);
            VERIFY_ARE_EQUAL(1.0, brush->GradientStops->GetAt(1)->Offset);

            // The end point is the unit vector (cos, sin) at the angle (single precision); the start stays at the origin.
            VERIFY_ARE_EQUAL(0.0, brush->StartPoint.X);
            VERIFY_ARE_EQUAL(0.0, brush->StartPoint.Y);
            VERIFY_IS_TRUE(std::fabs(brush->EndPoint.X - std::cos(radians)) < 1e-5);
            VERIFY_IS_TRUE(std::fabs(brush->EndPoint.Y - std::sin(radians)) < 1e-5);

            // Everything else keeps its default.
            VERIFY_ARE_EQUAL(static_cast<int>(BrushMappingMode::RelativeToBoundingBox), static_cast<int>(brush->MappingMode));
            VERIFY_ARE_EQUAL(static_cast<int>(GradientSpreadMethod::Pad), static_cast<int>(brush->SpreadMethod));
            VERIFY_ARE_EQUAL(1.0, brush->Opacity);
        }

        LOG_OUTPUT(L"A missing stop collection is rejected.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, HResultOf([&]() { ref new LinearGradientBrush(nullptr, 45.0); }));

        LOG_OUTPUT(L"A stop collection that already belongs to a brush is rejected and the owner keeps it.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, HResultOf([&]() { ref new LinearGradientBrush(stopCollections[0], 45.0); }));
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(stopCollections[0], brushes[0]->GradientStops));
        VERIFY_ARE_EQUAL(2u, stopCollections[0]->Size);
    });
}

void BrushFamilyCoverageIntegrationTests::VerifyLinearGradientBrushAngleFactoryRendersAlongAngle()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(600, 200), 1.0f);

    const double c_size = 100;
    const double c_pitch = 110;
    const double angles[] = { 0.0, 90.0, 45.0, 180.0, 270.0 };
    // The canvas is exactly as wide as its rectangles, so the capture has one pixel per DIP.
    const double c_canvasWidth = c_pitch * (ARRAYSIZE(angles) - 1) + c_size;
    const double samples[] = { 10.0, 50.0, 90.0 };

    Canvas^ canvas = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { canvas = nullptr; });
    });

    RunOnUIThread([&]()
    {
        canvas = ref new Canvas();
        canvas->Width = c_canvasWidth;
        canvas->Height = c_size;
        for (size_t i = 0; i < ARRAYSIZE(angles); ++i)
        {
            auto rectangle = ref new xaml_shapes::Rectangle();
            rectangle->Width = c_size;
            rectangle->Height = c_size;
            rectangle->Fill = ref new LinearGradientBrush(MakeRedToBlueStops(), angles[i]);
            Canvas::SetLeft(rectangle, c_pitch * i);
            canvas->Children->Append(rectangle);
        }
        wh->WindowContent = canvas;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(canvas);

    auto captured = CaptureElement(canvas, c_canvasWidth);
    VERIFY_ARE_EQUAL(1.0, captured->scale);

    for (size_t i = 0; i < ARRAYSIZE(angles); ++i)
    {
        LOG_OUTPUT(L"Angle %.0f degrees", angles[i]);
        const double left = c_pitch * i;
        // The end point (cos, sin) is in units of the bounding box, which is square here, so the gradient position
        // of a pixel center (u, v) in [0, 1] is its projection on the end point: u * cos + v * sin.
        const double radians = angles[i] * c_pi / 180.0;
        for (const double y : samples)
        {
            for (const double x : samples)
            {
                const double u = (x + 0.5) / c_size;
                const double v = (y + 0.5) / c_size;
                const double t = u * std::cos(radians) + v * std::sin(radians);
                captured->VerifyColor(left + x, y, RedToBlueAt(t));
            }
        }
    }
}

void BrushFamilyCoverageIntegrationTests::VerifyBrushCollectionInsertAtOrderingAndBounds()
{
    TestCleanupWrapper cleanup;

    BrushCollection^ brushes = nullptr;
    std::vector<Brush^> held;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            held.clear();
            brushes = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        brushes = ref new BrushCollection();
        VERIFY_ARE_EQUAL(0u, brushes->Size);

        auto first = MakeSolidBrush(0xFF, 0x00, 0x00);
        auto middle = MakeSolidBrush(0x00, 0xFF, 0x00);
        auto last = MakeSolidBrush(0x00, 0x00, 0xFF);
        auto front = MakeSolidBrush(0xFF, 0xFF, 0x00);
        Brush^ gradient = ref new LinearGradientBrush(MakeRedToBlueStops(), 0.0);
        held = { first, middle, last, front, gradient };

        LOG_OUTPUT(L"An index past the end of an empty collection is rejected.");
        VERIFY_ARE_EQUAL(E_BOUNDS, HResultOf([&]() { brushes->InsertAt(1, first); }));
        VERIFY_ARE_EQUAL(0u, brushes->Size);

        LOG_OUTPUT(L"Insert into the empty collection.");
        brushes->InsertAt(0, first);
        VerifyBrushOrder(brushes, { first });

        LOG_OUTPUT(L"Insert at index == Size appends.");
        brushes->InsertAt(brushes->Size, last);
        VerifyBrushOrder(brushes, { first, last });

        LOG_OUTPUT(L"Insert in the middle.");
        brushes->InsertAt(1, middle);
        VerifyBrushOrder(brushes, { first, middle, last });

        LOG_OUTPUT(L"Insert at the front.");
        brushes->InsertAt(0, front);
        VerifyBrushOrder(brushes, { front, first, middle, last });

        LOG_OUTPUT(L"Brushes of another type can be inserted too.");
        brushes->InsertAt(2, gradient);
        VerifyBrushOrder(brushes, { front, first, gradient, middle, last });

        LOG_OUTPUT(L"An index of Size + 1 is rejected and the order is unchanged.");
        VERIFY_ARE_EQUAL(E_BOUNDS, HResultOf([&]() { brushes->InsertAt(brushes->Size + 1, first); }));
        VerifyBrushOrder(brushes, { front, first, gradient, middle, last });

        LOG_OUTPUT(L"A missing brush is rejected and the order is unchanged.");
        VERIFY_ARE_EQUAL(E_INVALIDARG, HResultOf([&]() { brushes->InsertAt(1, nullptr); }));
        VERIFY_ARE_EQUAL(E_INVALIDARG, HResultOf([&]() { brushes->Append(nullptr); }));
        VerifyBrushOrder(brushes, { front, first, gradient, middle, last });

        LOG_OUTPUT(L"The collection keeps the brushes it was given.");
        VerifySolidColor(brushes->GetAt(0), 0xFF, 0xFF, 0x00);
        VerifySolidColor(brushes->GetAt(1), 0xFF, 0x00, 0x00);
        auto insertedGradient = dynamic_cast<LinearGradientBrush^>(brushes->GetAt(2));
        VERIFY_IS_NOT_NULL(insertedGradient);
        if (insertedGradient != nullptr)
        {
            VERIFY_ARE_EQUAL(2u, insertedGradient->GradientStops->Size);
        }
        VerifySolidColor(brushes->GetAt(3), 0x00, 0xFF, 0x00);
        VerifySolidColor(brushes->GetAt(4), 0x00, 0x00, 0xFF);
    });
}

void BrushFamilyCoverageIntegrationTests::VerifyBrushCollectionRemoveAtSetAtAndClear()
{
    TestCleanupWrapper cleanup;

    BrushCollection^ brushes = nullptr;
    BrushCollection^ other = nullptr;
    std::vector<Brush^> held;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            held.clear();
            brushes = nullptr;
            other = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        brushes = ref new BrushCollection();
        other = ref new BrushCollection();
        Brush^ a = MakeSolidBrush(0x10, 0x00, 0x00);
        Brush^ b = MakeSolidBrush(0x00, 0x20, 0x00);
        Brush^ c = MakeSolidBrush(0x00, 0x00, 0x30);
        Brush^ d = MakeSolidBrush(0x40, 0x40, 0x00);
        Brush^ e = MakeSolidBrush(0x00, 0x50, 0x50);
        Brush^ f = MakeSolidBrush(0x60, 0x00, 0x60);
        held = { a, b, c, d, e, f };
        for (Brush^ brush : { a, b, c, d, e })
        {
            brushes->Append(brush);
        }
        VerifyBrushOrder(brushes, { a, b, c, d, e });

        LOG_OUTPUT(L"RemoveAt in the middle.");
        brushes->RemoveAt(2);
        VerifyBrushOrder(brushes, { a, b, d, e });
        VerifySolidColor(c, 0x00, 0x00, 0x30);
        unsigned int index = 0;
        VERIFY_IS_FALSE(brushes->IndexOf(c, &index));

        LOG_OUTPUT(L"The removed brush can be used in another collection.");
        other->Append(c);
        VerifyBrushOrder(other, { c });
        VerifyBrushOrder(brushes, { a, b, d, e });

        LOG_OUTPUT(L"RemoveAt at the front.");
        brushes->RemoveAt(0);
        VerifyBrushOrder(brushes, { b, d, e });
        VerifySolidColor(a, 0x10, 0x00, 0x00);

        LOG_OUTPUT(L"RemoveAtEnd removes the last brush.");
        brushes->RemoveAtEnd();
        VerifyBrushOrder(brushes, { b, d });
        VerifySolidColor(e, 0x00, 0x50, 0x50);

        LOG_OUTPUT(L"SetAt replaces the brush at the index and keeps the others in place.");
        brushes->SetAt(1, f);
        VerifyBrushOrder(brushes, { b, f });
        VerifySolidColor(d, 0x40, 0x40, 0x00);
        brushes->SetAt(0, d);
        VerifyBrushOrder(brushes, { d, f });

        LOG_OUTPUT(L"Indexes past the end and a missing brush are rejected and the collection is unchanged.");
        VERIFY_ARE_EQUAL(E_BOUNDS, HResultOf([&]() { brushes->RemoveAt(brushes->Size); }));
        VERIFY_ARE_EQUAL(E_BOUNDS, HResultOf([&]() { brushes->SetAt(brushes->Size, a); }));
        VERIFY_ARE_EQUAL(E_INVALIDARG, HResultOf([&]() { brushes->SetAt(0, nullptr); }));
        VerifyBrushOrder(brushes, { d, f });

        LOG_OUTPUT(L"Clear removes every brush and leaves the removed brushes and the other collection alone.");
        brushes->Clear();
        VERIFY_ARE_EQUAL(0u, brushes->Size);
        VERIFY_IS_FALSE(brushes->IndexOf(d, &index));
        VerifySolidColor(d, 0x40, 0x40, 0x00);
        VerifySolidColor(f, 0x60, 0x00, 0x60);
        VerifyBrushOrder(other, { c });

        LOG_OUTPUT(L"Clearing an empty collection succeeds and the collection can be filled again.");
        brushes->Clear();
        VERIFY_ARE_EQUAL(0u, brushes->Size);
        brushes->Append(d);
        brushes->InsertAt(0, a);
        VerifyBrushOrder(brushes, { a, d });
        brushes->Clear();
        VERIFY_ARE_EQUAL(0u, brushes->Size);
    });
}

void BrushFamilyCoverageIntegrationTests::VerifyXamlCompositionBrushBaseOnElementConnectedFailureFailsConnect()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    // An application-chosen failure that has no other meaning in Xaml.
    const HRESULT c_appFailure = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);

    ComPtr<PrivateOverridesCompositionBrush> outer;
    Brush^ brush = nullptr;
    Border^ failing = nullptr;
    Border^ succeeding = nullptr;
    StackPanel^ panel = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            failing = succeeding = nullptr;
            panel = nullptr;
            brush = nullptr;
            outer.Reset();
        });
    });

    RunOnUIThread([&]()
    {
        VERIFY_SUCCEEDED(::Microsoft::WRL::MakeAndInitialize<PrivateOverridesCompositionBrush>(&outer));
        ComPtr<abi_media::IBrush> abiBrush;
        if (outer)
        {
            VERIFY_SUCCEEDED(outer.As(&abiBrush));
        }
        if (!abiBrush)
        {
            outer.Reset();
            return;
        }
        brush = reinterpret_cast<Brush^>(abiBrush.Get());
        failing = MakeBorder(nullptr, 40);
        succeeding = MakeBorder(nullptr, 40);
        panel = ref new StackPanel();
        panel->Children->Append(failing);
        panel->Children->Append(succeeding);
        wh->WindowContent = panel;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(outer.Get());
    VERIFY_IS_NOT_NULL(panel);
    if (!outer || panel == nullptr)
    {
        return;
    }

    LOG_OUTPUT(L"OnElementConnected fails: painting a live element with the brush fails with that error.");
    HRESULT failedHr = S_OK;
    RunOnUIThread([&]()
    {
        outer->SetResult(c_appFailure);
        failedHr = HResultOf([&]() { failing->Background = brush; });
    });
    VERIFY_ARE_EQUAL(c_appFailure, failedHr);

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(outer->ConnectedElements().size()));
        VERIFY_ARE_EQUAL(1, outer->ConnectedCount(failing));
    });

    LOG_OUTPUT(L"OnElementConnected succeeds: another element is reported and painted with the brush.");
    HRESULT succeededHr = E_FAIL;
    RunOnUIThread([&]()
    {
        outer->SetResult(S_OK);
        succeededHr = HResultOf([&]() { succeeding->Background = brush; });
    });
    wh->WaitForIdle();
    VERIFY_SUCCEEDED(succeededHr);

    RunOnUIThread([&]()
    {
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(outer->ConnectedElements().size()));
        VERIFY_ARE_EQUAL(1, outer->ConnectedCount(failing));
        VERIFY_ARE_EQUAL(1, outer->ConnectedCount(succeeding));
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(brush, succeeding->Background));
    });
}

void BrushFamilyCoverageIntegrationTests::VerifyXamlCompositionBrushBasePerXamlRootBrushIsRendered()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 200), 1.0f);

    const double c_size = 100;
    const double c_canvasWidth = 220;

    Canvas^ host = nullptr;
    XcbPurpleBrush^ perRootBrush = nullptr;
    XcbPurpleBrush^ singletonOnlyBrush = nullptr;
    Border^ perRootBorder = nullptr;
    Border^ singletonOnlyBorder = nullptr;
    ComPtr<abi_comp::ICompositionBrush> redBrush;
    ComPtr<abi_media::IXamlCompositionBrushBasePrivates> privates;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            perRootBorder = singletonOnlyBorder = nullptr;
            perRootBrush = singletonOnlyBrush = nullptr;
            host = nullptr;
            privates.Reset();
            redBrush.Reset();
        });
    });

    RunOnUIThread([&]()
    {
        host = ref new Canvas();
        host->Width = c_canvasWidth;
        host->Height = c_size;
        wh->WindowContent = host;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(host);

    LOG_OUTPUT(L"Giving one brush a composition brush for the XamlRoot before it is used for an element.");
    RunOnUIThread([&]()
    {
        auto compositor = CompositionTarget::GetCompositorForCurrentThread();
        redBrush = AsAbiCompositionBrush(compositor->CreateColorBrush(Microsoft::UI::Colors::Red));

        perRootBrush = ref new XcbPurpleBrush();
        singletonOnlyBrush = ref new XcbPurpleBrush();
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(perRootBrush)->QueryInterface(IID_PPV_ARGS(&privates)));
        auto xamlRoot = host->XamlRoot;
        VERIFY_IS_NOT_NULL(xamlRoot);
        if (!privates || !redBrush || xamlRoot == nullptr)
        {
            return;
        }
        VERIFY_SUCCEEDED(privates->SetBrushForXamlRoot(reinterpret_cast<IInspectable*>(xamlRoot), redBrush.Get()));

        perRootBorder = MakeBorder(perRootBrush, c_size);
        singletonOnlyBorder = MakeBorder(singletonOnlyBrush, c_size);
        Canvas::SetLeft(singletonOnlyBorder, c_size + 20);
        host->Children->Append(perRootBorder);
        host->Children->Append(singletonOnlyBorder);
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(perRootBorder);
    VERIFY_IS_TRUE(privates.Get() != nullptr);
    if (perRootBorder == nullptr || !privates)
    {
        return;
    }

    RunOnUIThread([&]()
    {
        VERIFY_IS_TRUE(perRootBrush->IsConnectedCalled());
        VERIFY_IS_TRUE(singletonOnlyBrush->IsConnectedCalled());
    });

    LOG_OUTPUT(L"The per-XamlRoot brush is drawn; the other element draws the brush set on its XamlCompositionBrushBase.");
    auto captured = CaptureElementWhen(host, c_canvasWidth, c_size / 2, c_size / 2,
        [](uint32_t pixel) { return IsNearColor(pixel, c_argbRed); });
    captured->VerifyColor(c_size / 2, c_size / 2, c_argbRed);
    captured->VerifyColor(c_size + 20 + c_size / 2, c_size / 2, c_argbPurple);
}

void BrushFamilyCoverageIntegrationTests::VerifyAnimatedSharedXamlCompositionBrushIsClonedPerElement()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    XcbPurpleBrush^ shared = nullptr;
    Border^ animatedBorder = nullptr;
    Border^ untouchedBorder = nullptr;
    Storyboard^ storyboard = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            storyboard = nullptr;
            animatedBorder = untouchedBorder = nullptr;
            shared = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        shared = ref new XcbPurpleBrush();
        animatedBorder = MakeBorder(shared, 40);
        untouchedBorder = MakeBorder(shared, 40);
        auto panel = ref new StackPanel();
        panel->Children->Append(animatedBorder);
        panel->Children->Append(untouchedBorder);
        wh->WindowContent = panel;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(untouchedBorder);

    RunOnUIThread([&]()
    {
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(shared, animatedBorder->Background));
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(shared, untouchedBorder->Background));

        auto animation = ref new DoubleAnimation();
        animation->To = 0.5;
        animation->EnableDependentAnimation = true;
        wf::TimeSpan zero;
        zero.Duration = 0;
        animation->Duration = DurationHelper::FromTimeSpan(zero);
        Storyboard::SetTarget(animation, animatedBorder);
        Storyboard::SetTargetProperty(animation, L"(Border.Background).(Brush.Opacity)");
        storyboard = ref new Storyboard();
        storyboard->Children->Append(animation);
        storyboard->Begin();
    });

    const bool applied = WaitForConditionOnUIThread([&]()
    {
        return animatedBorder->Background != nullptr && animatedBorder->Background->Opacity == 0.5;
    });
    VERIFY_IS_TRUE(applied);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"The animated element has its own brush with the animated opacity.");
        auto copy = animatedBorder->Background;
        VERIFY_IS_NOT_NULL(copy);
        if (copy != nullptr)
        {
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(shared, copy));
            VERIFY_IS_NOT_NULL(dynamic_cast<XamlCompositionBrushBase^>(copy));
            VERIFY_ARE_EQUAL(0.5, copy->Opacity);
        }

        LOG_OUTPUT(L"The other element still uses the shared brush, which is unchanged.");
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(shared, untouchedBorder->Background));
        VERIFY_ARE_EQUAL(1.0, shared->Opacity);
    });
}

void BrushFamilyCoverageIntegrationTests::VerifyTileBrushSubclassDefaultsAndProperties()
{
    TestCleanupWrapper cleanup;

    BrushFamilyTileBrush^ brush = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { brush = nullptr; });
    });

    RunOnUIThread([&]()
    {
        brush = ref new BrushFamilyTileBrush();
        VERIFY_IS_NOT_NULL(dynamic_cast<TileBrush^>(brush));

        LOG_OUTPUT(L"Defaults.");
        VERIFY_ARE_EQUAL(static_cast<int>(AlignmentX::Center), static_cast<int>(brush->AlignmentX));
        VERIFY_ARE_EQUAL(static_cast<int>(AlignmentY::Center), static_cast<int>(brush->AlignmentY));
        VERIFY_ARE_EQUAL(static_cast<int>(Stretch::Fill), static_cast<int>(brush->Stretch));
        VERIFY_ARE_EQUAL(1.0, brush->Opacity);

        LOG_OUTPUT(L"The tile and Brush properties can be changed and read back independently.");
        brush->AlignmentX = AlignmentX::Left;
        brush->AlignmentY = AlignmentY::Bottom;
        brush->Stretch = Stretch::UniformToFill;
        brush->Opacity = 0.25;
        auto rotate = ref new RotateTransform();
        rotate->Angle = 30;
        brush->RelativeTransform = rotate;
        VERIFY_ARE_EQUAL(static_cast<int>(AlignmentX::Left), static_cast<int>(brush->AlignmentX));
        VERIFY_ARE_EQUAL(static_cast<int>(AlignmentY::Bottom), static_cast<int>(brush->AlignmentY));
        VERIFY_ARE_EQUAL(static_cast<int>(Stretch::UniformToFill), static_cast<int>(brush->Stretch));
        VERIFY_ARE_EQUAL(0.25, brush->Opacity);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(rotate, brush->RelativeTransform));
        brush->AlignmentX = AlignmentX::Right;
        VERIFY_ARE_EQUAL(static_cast<int>(AlignmentX::Right), static_cast<int>(brush->AlignmentX));
        VERIFY_ARE_EQUAL(static_cast<int>(AlignmentY::Bottom), static_cast<int>(brush->AlignmentY));
        VERIFY_ARE_EQUAL(static_cast<int>(Stretch::UniformToFill), static_cast<int>(brush->Stretch));
    });
}

void BrushFamilyCoverageIntegrationTests::VerifyVirtualSurfaceImageBrushInResourceDictionaryReportsVisibleBounds()
{
    TestCleanupWrapper cleanup;

    // The brush has two parents: the dictionary that stores it and the element it paints.
    VerifyVirtualSurfaceImageSourcesReportVisibleBounds(1, [](Canvas^ content, const std::vector<ImageBrush^>& brushes)
    {
        content->Resources->Insert(L"VsisBrush", brushes[0]);
        content->Background = brushes[0];
    });
}

void BrushFamilyCoverageIntegrationTests::VerifyImageBrushWithNanTransformStillLoadsAndRendersAfterItsTransformIsReset()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    auto state = std::make_shared<ImageLoadState>();
    ImageBrush^ brush = nullptr;
    Border^ border = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            brush = nullptr;
            border = nullptr;
            wh->WindowContent = nullptr;
        });
    });

    // The scale of a matrix with NaN factors is taken as zero when the decode size of the image for the brush is worked out.
    RunOnUIThread([&]()
    {
        auto bitmap = CreateObservedBitmapImage(state);
        bitmap->UriSource = ref new wf::Uri(GetPackageFolder() + L"resources\\native\\external\\foundation\\graphics\\image\\80x80Checker.png");
        brush = ref new ImageBrush();
        brush->ImageSource = bitmap;
        brush->Stretch = Stretch::Fill;
        Matrix nan = {};
        nan.M11 = std::numeric_limits<double>::quiet_NaN();
        nan.M22 = std::numeric_limits<double>::quiet_NaN();
        auto transform = ref new MatrixTransform();
        transform->Matrix = nan;
        brush->Transform = transform;
        border = MakeBorder(brush, 100);
        wh->WindowContent = border;
    });
    VERIFY_IS_TRUE(WaitForImageOpened(state));
    wh->WaitForIdle();
    wf::Size size;
    RunOnUIThread([&]() { size = wf::Size(static_cast<float>(border->ActualWidth), static_cast<float>(border->ActualHeight)); });
    VERIFY_ARE_EQUAL(100.0f, size.Width);
    VERIFY_ARE_EQUAL(100.0f, size.Height);

    RunOnUIThread([&]() { brush->Transform = ref new MatrixTransform(); });
    wh->WaitForIdle();
    auto capture = CaptureElement(border, 1.0);
    VERIFY_ARE_EQUAL(100, capture->width);
    VERIFY_ARE_EQUAL(100, capture->height);
    for (int y : { 25, 75 })
    {
        for (int x : { 25, 75 })
        {
            const uint32_t pixel = capture->pixels[static_cast<size_t>(y) * capture->width + x];
            LOG_OUTPUT(L"Pixel (%d, %d) = %08x", x, y, pixel);
            VERIFY_IS_TRUE((pixel >> 24) == 0xFF);
        }
    }
}

void BrushFamilyCoverageIntegrationTests::VerifyElementWithTransform3DKeepsRenderingAfterADeviceReset()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;
    wh->SetWindowSizeOverrideWithScale(wf::Size(400, 300), 1.0f);

    xaml_shapes::Rectangle^ rect = nullptr;
    CompositeTransform3D^ transform3D = nullptr;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            transform3D = nullptr;
            rect = nullptr;
            wh->WindowContent = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        rect = ref new xaml_shapes::Rectangle();
        rect->Width = 100;
        rect->Height = 50;
        rect->Fill = MakeSolidBrush(0xFF, 0, 0);
        transform3D = ref new CompositeTransform3D();
        transform3D->TranslateX = 30;
        transform3D->RotationZ = 10;
        rect->Transform3D = transform3D;
        wh->WindowContent = rect;
    });
    wh->WaitForIdle();
    wh->SynchronouslyTickUIThread(3);

    LOG_OUTPUT(L"Resetting the composition device and its visuals.");
    RunOnUIThread([&]() { wh->ResetDeviceAndVisualsWithoutUIThreadTick(); });
    wh->SynchronouslyTickUIThread(3);
    RunOnUIThread([&]() { transform3D->TranslateX = 60; });
    wh->SynchronouslyTickUIThread(3);
    wh->WaitForIdle();

    wf::Size size;
    double translateX = 0;
    RunOnUIThread([&]()
    {
        size = wf::Size(static_cast<float>(rect->ActualWidth), static_cast<float>(rect->ActualHeight));
        translateX = transform3D->TranslateX;
    });
    VERIFY_ARE_EQUAL(100.0f, size.Width);
    VERIFY_ARE_EQUAL(50.0f, size.Height);
    VERIFY_ARE_EQUAL(60.0, translateX);

    // A capture of the element includes its 3D transform; with the transform reset the element fills the capture.
    RunOnUIThread([&]()
    {
        transform3D->TranslateX = 0;
        transform3D->RotationZ = 0;
    });
    wh->WaitForIdle();
    auto capture = CaptureElement(rect, 1.0);
    VERIFY_ARE_EQUAL(100, capture->width);
    VERIFY_ARE_EQUAL(50, capture->height);
    const uint32_t center = capture->pixels[static_cast<size_t>(25) * capture->width + 50];
    LOG_OUTPUT(L"Center pixel %08x", center);
    VERIFY_IS_TRUE(IsNearColor(center, c_argbRed));
}

} } } } } }
