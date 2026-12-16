// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GradientBrushCoverageIntegrationTests.h"
#include "../GraphicsCoverageTestHelpers.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <functional>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Animation;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

namespace
{
    const wchar_t c_stopColorPath[] = L"(Shape.Fill).(GradientBrush.GradientStops)[0].(GradientStop.Color)";
    const wchar_t c_opacityPath[] = L"(Shape.Fill).(Brush.Opacity)";
    const int c_maxPollTicks = 60;

    ::Windows::UI::Color MakeColor(unsigned char a, unsigned char r, unsigned char g, unsigned char b)
    {
        ::Windows::UI::Color color;
        color.A = a;
        color.R = r;
        color.G = g;
        color.B = b;
        return color;
    }

    ::Windows::UI::Color Red() { return MakeColor(0xFF, 0xFF, 0x00, 0x00); }
    ::Windows::UI::Color Blue() { return MakeColor(0xFF, 0x00, 0x00, 0xFF); }
    ::Windows::UI::Color Yellow() { return MakeColor(0xFF, 0xFF, 0xFF, 0x00); }
    ::Windows::UI::Color Green() { return MakeColor(0xFF, 0x00, 0x80, 0x00); }

    bool ColorsEqual(::Windows::UI::Color left, ::Windows::UI::Color right)
    {
        return left.A == right.A && left.R == right.R && left.G == right.G && left.B == right.B;
    }

    void VerifyColor(::Windows::UI::Color expected, ::Windows::UI::Color actual)
    {
        LOG_OUTPUT(L"Expected #%02X%02X%02X%02X, actual #%02X%02X%02X%02X",
            expected.A, expected.R, expected.G, expected.B, actual.A, actual.R, actual.G, actual.B);
        VERIFY_IS_TRUE(ColorsEqual(expected, actual));
    }

    // Evaluates condition on the UI thread once per UI tick until it holds or the bound is reached.
    bool PollOnUIThread(const std::function<bool()>& condition)
    {
        for (int tick = 0; tick < c_maxPollTicks; ++tick)
        {
            bool met = false;
            RunOnUIThread([&]()
            {
                try
                {
                    met = condition();
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"Poll condition threw 0x%08X", e->HResult);
                }
            });
            if (met)
            {
                return true;
            }
            TestServices::WindowHelper->SynchronouslyTickUIThread(1);
        }
        return false;
    }

    GradientStop^ MakeStop(::Windows::UI::Color color, double offset)
    {
        auto stop = ref new GradientStop();
        stop->Color = color;
        stop->Offset = offset;
        return stop;
    }

    xaml_shapes::Rectangle^ MakeRectangle(Brush^ fill)
    {
        auto rect = ref new xaml_shapes::Rectangle();
        rect->Width = 100;
        rect->Height = 20;
        rect->Fill = fill;
        return rect;
    }

    ::Windows::Foundation::TimeSpan ZeroSpan()
    {
        ::Windows::Foundation::TimeSpan span;
        span.Duration = 0;
        return span;
    }

    Storyboard^ BeginAnimation(Timeline^ animation, DependencyObject^ target, Platform::String^ path)
    {
        animation->Duration = DurationHelper::FromTimeSpan(ZeroSpan());
        Storyboard::SetTarget(animation, target);
        Storyboard::SetTargetProperty(animation, path);
        auto storyboard = ref new Storyboard();
        storyboard->Children->Append(animation);
        storyboard->Begin();
        return storyboard;
    }

    Storyboard^ BeginStopColorAnimation(DependencyObject^ target, ::Windows::UI::Color to)
    {
        auto animation = ref new ColorAnimation();
        animation->To = to;
        animation->EnableDependentAnimation = true;
        return BeginAnimation(animation, target, ref new Platform::String(c_stopColorPath));
    }

    Storyboard^ BeginOpacityAnimation(DependencyObject^ target, double to)
    {
        auto animation = ref new DoubleAnimation();
        animation->To = to;
        animation->EnableDependentAnimation = true;
        return BeginAnimation(animation, target, ref new Platform::String(c_opacityPath));
    }

    bool HasFirstStopColor(Brush^ brush, ::Windows::UI::Color color)
    {
        auto gradient = dynamic_cast<GradientBrush^>(brush);
        if (gradient == nullptr || gradient->GradientStops->Size == 0)
        {
            return false;
        }
        return ColorsEqual(gradient->GradientStops->GetAt(0)->Color, color);
    }

    bool HasOpacity(Brush^ brush, double opacity)
    {
        return brush != nullptr && brush->Opacity == opacity;
    }

    // Verifies that copy is a distinct brush with the same brush properties and distinct, equal stops,
    // except for the first stop color which is expected to be firstStopColor in the copy.
    void VerifyGradientCopy(LinearGradientBrush^ original, LinearGradientBrush^ copy, ::Windows::UI::Color firstStopColor)
    {
        VERIFY_IS_FALSE(ControlHelper::AreSameObject(original, copy));
        VERIFY_ARE_EQUAL(original->StartPoint.X, copy->StartPoint.X);
        VERIFY_ARE_EQUAL(original->StartPoint.Y, copy->StartPoint.Y);
        VERIFY_ARE_EQUAL(original->EndPoint.X, copy->EndPoint.X);
        VERIFY_ARE_EQUAL(original->EndPoint.Y, copy->EndPoint.Y);
        VERIFY_ARE_EQUAL(static_cast<int>(original->SpreadMethod), static_cast<int>(copy->SpreadMethod));
        VERIFY_ARE_EQUAL(static_cast<int>(original->MappingMode), static_cast<int>(copy->MappingMode));
        VERIFY_ARE_EQUAL(static_cast<int>(original->ColorInterpolationMode), static_cast<int>(copy->ColorInterpolationMode));

        auto originalStops = original->GradientStops;
        auto copyStops = copy->GradientStops;
        VERIFY_IS_FALSE(ControlHelper::AreSameObject(originalStops, copyStops));
        VERIFY_ARE_EQUAL(originalStops->Size, copyStops->Size);
        if (originalStops->Size != copyStops->Size)
        {
            return;
        }

        for (unsigned int i = 0; i < copyStops->Size; ++i)
        {
            LOG_OUTPUT(L"Comparing stop %u", i);
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(originalStops->GetAt(i), copyStops->GetAt(i)));
            VERIFY_ARE_EQUAL(originalStops->GetAt(i)->Offset, copyStops->GetAt(i)->Offset);
            VerifyColor(i == 0 ? firstStopColor : originalStops->GetAt(i)->Color, copyStops->GetAt(i)->Color);
        }
    }

    void VerifyInsertAtRejected(GradientStopCollection^ stops, unsigned int index)
    {
        const unsigned int sizeBefore = stops->Size;
        LOG_OUTPUT(L"InsertAt(%u) with Size %u is expected to fail.", index, sizeBefore);
        HRESULT hr = S_OK;
        {
            DisableErrorReportingScopeGuard disableErrors;
            try
            {
                stops->InsertAt(index, MakeStop(Red(), 0.0));
            }
            catch (Platform::Exception^ e)
            {
                hr = e->HResult;
            }
        }
        VERIFY_ARE_EQUAL(E_BOUNDS, hr);
        VERIFY_ARE_EQUAL(sizeBefore, stops->Size);
    }

    void VerifyStopOrder(GradientStopCollection^ stops, const std::vector<GradientStop^>& expected)
    {
        VERIFY_ARE_EQUAL(static_cast<unsigned int>(expected.size()), stops->Size);
        if (stops->Size != expected.size())
        {
            return;
        }
        for (unsigned int i = 0; i < stops->Size; ++i)
        {
            VERIFY_IS_TRUE(ControlHelper::AreSameObject(expected[i], stops->GetAt(i)));
        }
    }
}

bool GradientBrushCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool GradientBrushCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool GradientBrushCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void GradientBrushCoverageIntegrationTests::VerifyAnimatedSharedGradientBrushIsClonedPerElement()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    LinearGradientBrush^ shared;        // Three stops, shared by animatedRect and untouchedRect.
    LinearGradientBrush^ oneStop;       // One stop.
    LinearGradientBrush^ emptyStops;    // Stop collection created but empty.
    LinearGradientBrush^ nullStops;     // Stop collection never accessed.
    xaml_shapes::Rectangle^ animatedRect;
    xaml_shapes::Rectangle^ untouchedRect;
    xaml_shapes::Rectangle^ oneStopRect;
    xaml_shapes::Rectangle^ emptyStopsRect;
    xaml_shapes::Rectangle^ nullStopsRect;
    std::vector<Storyboard^> storyboards;
    LinearGradientBrush^ animatedCopy;

    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]()
        {
            storyboards.clear();
            shared = oneStop = emptyStops = nullStops = animatedCopy = nullptr;
            animatedRect = untouchedRect = oneStopRect = emptyStopsRect = nullStopsRect = nullptr;
        });
    });

    RunOnUIThread([&]()
    {
        shared = ref new LinearGradientBrush();
        shared->StartPoint = ::Windows::Foundation::Point(10, 20);
        shared->EndPoint = ::Windows::Foundation::Point(90, 80);
        shared->SpreadMethod = GradientSpreadMethod::Reflect;
        shared->MappingMode = BrushMappingMode::Absolute;
        shared->ColorInterpolationMode = ColorInterpolationMode::ScRgbLinearInterpolation;
        shared->Opacity = 0.75;
        shared->GradientStops->Append(MakeStop(Red(), 0.0));
        shared->GradientStops->Append(MakeStop(Blue(), 0.5));
        shared->GradientStops->Append(MakeStop(Yellow(), 1.0));

        oneStop = ref new LinearGradientBrush();
        oneStop->GradientStops->Append(MakeStop(Red(), 0.25));

        emptyStops = ref new LinearGradientBrush();
        VERIFY_ARE_EQUAL(0u, emptyStops->GradientStops->Size);

        nullStops = ref new LinearGradientBrush();

        animatedRect = MakeRectangle(shared);
        untouchedRect = MakeRectangle(shared);
        oneStopRect = MakeRectangle(oneStop);
        emptyStopsRect = MakeRectangle(emptyStops);
        nullStopsRect = MakeRectangle(nullStops);

        auto panel = ref new StackPanel();
        panel->Children->Append(animatedRect);
        panel->Children->Append(untouchedRect);
        panel->Children->Append(oneStopRect);
        panel->Children->Append(emptyStopsRect);
        panel->Children->Append(nullStopsRect);
        wh->WindowContent = panel;
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(nullStopsRect);

    LOG_OUTPUT(L"Animating the first stop color of two gradients and the opacity of the empty and null-stop gradients.");
    RunOnUIThread([&]()
    {
        storyboards.push_back(BeginStopColorAnimation(animatedRect, Green()));
        storyboards.push_back(BeginStopColorAnimation(oneStopRect, Green()));
        storyboards.push_back(BeginOpacityAnimation(emptyStopsRect, 0.5));
        storyboards.push_back(BeginOpacityAnimation(nullStopsRect, 0.5));
    });

    const bool animationsApplied = PollOnUIThread([&]()
    {
        return HasFirstStopColor(animatedRect->Fill, Green())
            && HasFirstStopColor(oneStopRect->Fill, Green())
            && HasOpacity(emptyStopsRect->Fill, 0.5)
            && HasOpacity(nullStopsRect->Fill, 0.5);
    });
    VERIFY_IS_TRUE(animationsApplied);

    RunOnUIThread([&]()
    {
        LOG_OUTPUT(L"The animated element has its own copy; the other element still uses the unchanged shared brush.");
        animatedCopy = dynamic_cast<LinearGradientBrush^>(animatedRect->Fill);
        VERIFY_IS_NOT_NULL(animatedCopy);
        if (animatedCopy == nullptr)
        {
            return;
        }
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(shared, untouchedRect->Fill));
        VerifyGradientCopy(shared, animatedCopy, Green());
        VERIFY_ARE_EQUAL(0.75, animatedCopy->Opacity);
        VerifyColor(Red(), shared->GradientStops->GetAt(0)->Color);

        LOG_OUTPUT(L"Single-stop gradient.");
        auto oneStopCopy = dynamic_cast<LinearGradientBrush^>(oneStopRect->Fill);
        VERIFY_IS_NOT_NULL(oneStopCopy);
        if (oneStopCopy != nullptr)
        {
            VerifyGradientCopy(oneStop, oneStopCopy, Green());
            VerifyColor(Red(), oneStop->GradientStops->GetAt(0)->Color);
        }

        LOG_OUTPUT(L"Gradient with an empty stop collection.");
        auto emptyCopy = dynamic_cast<LinearGradientBrush^>(emptyStopsRect->Fill);
        VERIFY_IS_NOT_NULL(emptyCopy);
        if (emptyCopy != nullptr)
        {
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(emptyStops, emptyCopy));
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(emptyStops->GradientStops, emptyCopy->GradientStops));
            VERIFY_ARE_EQUAL(0u, emptyCopy->GradientStops->Size);
            VERIFY_ARE_EQUAL(0.5, emptyCopy->Opacity);
            VERIFY_ARE_EQUAL(1.0, emptyStops->Opacity);
        }

        LOG_OUTPUT(L"Gradient whose stop collection was never created.");
        auto nullStopsCopy = dynamic_cast<LinearGradientBrush^>(nullStopsRect->Fill);
        VERIFY_IS_NOT_NULL(nullStopsCopy);
        if (nullStopsCopy != nullptr)
        {
            VERIFY_IS_FALSE(ControlHelper::AreSameObject(nullStops, nullStopsCopy));
            VERIFY_ARE_EQUAL(0.5, nullStopsCopy->Opacity);
            VERIFY_ARE_EQUAL(1.0, nullStops->Opacity);
            VERIFY_ARE_EQUAL(0u, nullStopsCopy->GradientStops->Size);
        }
    });
    VERIFY_IS_NOT_NULL(animatedCopy);
    if (animatedCopy == nullptr)
    {
        return;
    }

    LOG_OUTPUT(L"A second animation through the element's fill reuses the element's copy.");
    RunOnUIThread([&]()
    {
        storyboards.push_back(BeginOpacityAnimation(animatedRect, 0.5));
    });

    const bool opacityApplied = PollOnUIThread([&]()
    {
        return HasOpacity(animatedRect->Fill, 0.5);
    });
    VERIFY_IS_TRUE(opacityApplied);

    RunOnUIThread([&]()
    {
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(animatedCopy, animatedRect->Fill));
        VerifyColor(Green(), animatedCopy->GradientStops->GetAt(0)->Color);
        VERIFY_IS_TRUE(ControlHelper::AreSameObject(shared, untouchedRect->Fill));
        VERIFY_ARE_EQUAL(0.75, shared->Opacity);
        VerifyColor(Red(), shared->GradientStops->GetAt(0)->Color);
    });
}

void GradientBrushCoverageIntegrationTests::VerifyGradientStopCollectionInsertAtOrdering()
{
    TestCleanupWrapper cleanup;
    const auto& wh = TestServices::WindowHelper;

    LinearGradientBrush^ brush;
    auto release = wil::scope_exit([&]()
    {
        ReleaseOnUIThread([&]() { brush = nullptr; });
    });

    RunOnUIThread([&]()
    {
        brush = ref new LinearGradientBrush();
        wh->WindowContent = MakeRectangle(brush);
    });
    wh->WaitForIdle();
    VERIFY_IS_NOT_NULL(brush);

    RunOnUIThread([&]()
    {
        auto stops = brush->GradientStops;
        VERIFY_ARE_EQUAL(0u, stops->Size);

        LOG_OUTPUT(L"An index past the end of an empty collection is rejected.");
        VerifyInsertAtRejected(stops, 1);

        auto first = MakeStop(Red(), 0.0);
        auto middle = MakeStop(Blue(), 0.5);
        auto last = MakeStop(Yellow(), 1.0);
        auto front = MakeStop(Green(), 0.0);

        LOG_OUTPUT(L"Insert into the empty collection.");
        stops->InsertAt(0, first);
        VerifyStopOrder(stops, { first });

        LOG_OUTPUT(L"Insert at index == Size appends.");
        stops->InsertAt(stops->Size, last);
        VerifyStopOrder(stops, { first, last });

        LOG_OUTPUT(L"Insert in the middle.");
        stops->InsertAt(1, middle);
        VerifyStopOrder(stops, { first, middle, last });

        LOG_OUTPUT(L"Insert at the front.");
        stops->InsertAt(0, front);
        VerifyStopOrder(stops, { front, first, middle, last });

        LOG_OUTPUT(L"An index of Size + 1 is rejected and the order is unchanged.");
        VerifyInsertAtRejected(stops, stops->Size + 1);
        VerifyStopOrder(stops, { front, first, middle, last });
    });
    wh->WaitForIdle();

    LOG_OUTPUT(L"After rendering, the live brush keeps the inserted order.");
    RunOnUIThread([&]()
    {
        auto stops = brush->GradientStops;
        VERIFY_ARE_EQUAL(4u, stops->Size);
        if (stops->Size != 4)
        {
            return;
        }
        const ::Windows::UI::Color expectedColors[] = { Green(), Red(), Blue(), Yellow() };
        const double expectedOffsets[] = { 0.0, 0.0, 0.5, 1.0 };
        for (unsigned int i = 0; i < 4; ++i)
        {
            VERIFY_ARE_EQUAL(expectedOffsets[i], stops->GetAt(i)->Offset);
            VerifyColor(expectedColors[i], stops->GetAt(i)->Color);
        }
    });
}

} } } } } }
