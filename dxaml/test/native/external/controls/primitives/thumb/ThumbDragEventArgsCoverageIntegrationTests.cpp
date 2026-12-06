// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ThumbDragEventArgsCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <SafeEventRegistration.h>

#undef GetCurrentTime
#include <Microsoft.UI.Xaml.h>

#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace abi_primitives = ABI::Microsoft::UI::Xaml::Controls::Primitives;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Primitives { namespace Thumb {

    // App-defined classes deriving from the unsealed drag event args runtime classes. Constructing one activates the
    // XAML args as the composed inner object of this outer object.
    ref class CoverageDerivedDragStartedEventArgs sealed : public xaml_primitives::DragStartedEventArgs
    {
    public:
        CoverageDerivedDragStartedEventArgs(double horizontalOffset, double verticalOffset)
            : xaml_primitives::DragStartedEventArgs(horizontalOffset, verticalOffset)
        {
        }
    };

    ref class CoverageDerivedDragDeltaEventArgs sealed : public xaml_primitives::DragDeltaEventArgs
    {
    public:
        CoverageDerivedDragDeltaEventArgs(double horizontalChange, double verticalChange)
            : xaml_primitives::DragDeltaEventArgs(horizontalChange, verticalChange)
        {
        }
    };

    // A plain app object used as the controlling outer object in ABI factory calls.
    ref class CoverageDragArgsAggregationOuter sealed
    {
    };

    namespace
    {
        // Injected pointer positions are rounded to whole physical pixels.
        const double c_pointerRoundingTolerance = 1.5;

        uintptr_t GetIdentity(IUnknown* object)
        {
            wrl::ComPtr<IUnknown> identity;
            if (object == nullptr || FAILED(object->QueryInterface(IID_PPV_ARGS(&identity))))
            {
                return 0;
            }

            return reinterpret_cast<uintptr_t>(identity.Get());
        }

        uintptr_t GetIdentity(Platform::Object^ object)
        {
            return GetIdentity(reinterpret_cast<IUnknown*>(object));
        }

        uint64_t GetBits(double value)
        {
            uint64_t bits = 0;
            static_assert(sizeof(bits) == sizeof(value), "double must be 64 bits");
            std::memcpy(&bits, &value, sizeof(bits));
            return bits;
        }

        // NaN must stay NaN; every other value, including the sign of zero, must come back bit-for-bit.
        void VerifyDoublePreserved(double expected, double actual, const wchar_t* name)
        {
            if (std::isnan(expected))
            {
                VERIFY_IS_TRUE(std::isnan(actual), WEX::Common::String().Format(L"%s: expected NaN, got %g", name, actual));
            }
            else
            {
                VERIFY_ARE_EQUAL(GetBits(expected), GetBits(actual),
                    WEX::Common::String().Format(L"%s: expected %g (bits 0x%016llx), got %g (bits 0x%016llx)",
                        name, expected, GetBits(expected), actual, GetBits(actual)));
            }
        }

        std::vector<double> GetBoundaryValues()
        {
            return {
                0.0,
                -0.0,
                1.25,
                -640.5,
                (std::numeric_limits<double>::max)(),
                -(std::numeric_limits<double>::max)(),
                (std::numeric_limits<double>::min)(),
                std::numeric_limits<double>::denorm_min(),
                std::numeric_limits<double>::infinity(),
                -std::numeric_limits<double>::infinity(),
                std::numeric_limits<double>::quiet_NaN(),
            };
        }

        // Returns the interface ids reported by IInspectable::GetIids.
        std::vector<GUID> GetIids(IInspectable* inspectable)
        {
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(inspectable->GetIids(&count, &iids));
            std::vector<GUID> result(iids, iids + count);
            ::CoTaskMemFree(iids);
            return result;
        }

        bool ContainsIid(const std::vector<GUID>& iids, const GUID& iid)
        {
            for (const auto& candidate : iids)
            {
                if (InlineIsEqualGUID(candidate, iid))
                {
                    return true;
                }
            }
            return false;
        }

        // Every interface the object reports must actually be implemented.
        void VerifyEveryReportedIidIsImplemented(IInspectable* inspectable, const std::vector<GUID>& iids)
        {
            for (const auto& iid : iids)
            {
                wrl::ComPtr<IUnknown> queried;
                VERIFY_SUCCEEDED(inspectable->QueryInterface(iid, reinterpret_cast<void**>(queried.GetAddressOf())));
                VERIFY_IS_NOT_NULL(queried.Get());
            }
        }

        std::wstring GetRuntimeClassName(IInspectable* inspectable)
        {
            wrl::Wrappers::HString name;
            VERIFY_SUCCEEDED(inspectable->GetRuntimeClassName(name.GetAddressOf()));
            return std::wstring(name.GetRawBuffer(nullptr));
        }

        // Releases the left mouse button over the element if the test leaves the pressed interval early, so the button
        // is not left pressed for following tests. It must not throw while the stack unwinds.
        auto ReleaseMouseOnExit(xaml::FrameworkElement^ element)
        {
            return wil::scope_exit([element]()
            {
                try
                {
                    TestServices::InputHelper->MouseButtonUp(element, 0, 0, MouseButton::Left);
                }
                catch (...)
                {
                }
            });
        }

        struct DragStartObservation
        {
            int startedCount = 0;
            int completedCount = 0;
            double horizontalOffset = std::numeric_limits<double>::quiet_NaN();
            double verticalOffset = std::numeric_limits<double>::quiet_NaN();
            bool senderIsThumb = false;
            std::shared_ptr<Event> completedEvent = std::make_shared<Event>();
        };
    }

    bool ThumbDragEventArgsCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ThumbDragEventArgsCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ThumbDragEventArgsCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ThumbDragEventArgsCoverageIntegrationTests::DragStartedEventArgsConstructorPreservesOffsets()
    {
        TestCleanupWrapper cleanup;

        const auto values = GetBoundaryValues();
        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < values.size(); ++i)
            {
                const double value = values[i];
                // A distinct ordinary value on the other axis shows that the axes are stored independently.
                const double other = 7.5 + static_cast<double>(i);
                LOG_OUTPUT(L"DragStartedEventArgs with %g (bits 0x%016llx) and %g", value, GetBits(value), other);

                auto horizontal = ref new xaml_primitives::DragStartedEventArgs(value, other);
                VerifyDoublePreserved(value, horizontal->HorizontalOffset, L"HorizontalOffset");
                VerifyDoublePreserved(other, horizontal->VerticalOffset, L"VerticalOffset");

                auto vertical = ref new xaml_primitives::DragStartedEventArgs(other, value);
                VerifyDoublePreserved(other, vertical->HorizontalOffset, L"HorizontalOffset");
                VerifyDoublePreserved(value, vertical->VerticalOffset, L"VerticalOffset");

                // Args created by the app have not been raised, so they have no source.
                VERIFY_IS_NULL(horizontal->OriginalSource);

                // Each instance keeps its own values.
                VerifyDoublePreserved(value, horizontal->HorizontalOffset, L"HorizontalOffset (re-read)");
            }
        });
    }

    void ThumbDragEventArgsCoverageIntegrationTests::DragDeltaEventArgsConstructorPreservesChanges()
    {
        TestCleanupWrapper cleanup;

        const auto values = GetBoundaryValues();
        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < values.size(); ++i)
            {
                const double value = values[i];
                const double other = -3.25 - static_cast<double>(i);
                LOG_OUTPUT(L"DragDeltaEventArgs with %g (bits 0x%016llx) and %g", value, GetBits(value), other);

                auto horizontal = ref new xaml_primitives::DragDeltaEventArgs(value, other);
                VerifyDoublePreserved(value, horizontal->HorizontalChange, L"HorizontalChange");
                VerifyDoublePreserved(other, horizontal->VerticalChange, L"VerticalChange");

                auto vertical = ref new xaml_primitives::DragDeltaEventArgs(other, value);
                VerifyDoublePreserved(other, vertical->HorizontalChange, L"HorizontalChange");
                VerifyDoublePreserved(value, vertical->VerticalChange, L"VerticalChange");

                VERIFY_IS_NULL(vertical->OriginalSource);
            }
        });
    }

    void ThumbDragEventArgsCoverageIntegrationTests::DerivedDragStartedAndDeltaEventArgsKeepConstructorValues()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            auto startedFirst = ref new CoverageDerivedDragStartedEventArgs(-15.5, 33.25);
            auto startedSecond = ref new CoverageDerivedDragStartedEventArgs(0.25, -1.0);
            auto delta = ref new CoverageDerivedDragDeltaEventArgs(48.0, -0.5);

            xaml_primitives::DragStartedEventArgs^ startedFirstAsBase = startedFirst;
            VERIFY_ARE_EQUAL(-15.5, startedFirstAsBase->HorizontalOffset);
            VERIFY_ARE_EQUAL(33.25, startedFirstAsBase->VerticalOffset);

            xaml_primitives::DragStartedEventArgs^ startedSecondAsBase = startedSecond;
            VERIFY_ARE_EQUAL(0.25, startedSecondAsBase->HorizontalOffset);
            VERIFY_ARE_EQUAL(-1.0, startedSecondAsBase->VerticalOffset);

            xaml_primitives::DragDeltaEventArgs^ deltaAsBase = delta;
            VERIFY_ARE_EQUAL(48.0, deltaAsBase->HorizontalChange);
            VERIFY_ARE_EQUAL(-0.5, deltaAsBase->VerticalChange);

            // The composed XAML object belongs to the derived object: casting back through the base projection returns
            // the same derived object, and two derived instances are distinct objects.
            auto roundTrip = dynamic_cast<CoverageDerivedDragStartedEventArgs^>(static_cast<Platform::Object^>(startedFirstAsBase));
            VERIFY_IS_NOT_NULL(roundTrip);
            VERIFY_ARE_EQUAL(GetIdentity(startedFirst), GetIdentity(roundTrip));
            VERIFY_ARE_NOT_EQUAL(GetIdentity(startedFirst), GetIdentity(startedSecond));

            auto deltaRoundTrip = dynamic_cast<CoverageDerivedDragDeltaEventArgs^>(static_cast<Platform::Object^>(deltaAsBase));
            VERIFY_IS_NOT_NULL(deltaRoundTrip);
            VERIFY_ARE_EQUAL(GetIdentity(delta), GetIdentity(deltaRoundTrip));

            // Both derived types are routed event args.
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml::RoutedEventArgs^>(static_cast<Platform::Object^>(startedSecond)));
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml::RoutedEventArgs^>(static_cast<Platform::Object^>(delta)));
        });
    }

    void ThumbDragEventArgsCoverageIntegrationTests::DragStartedAndDeltaFactoriesValidateAbiArgumentsAndIdentity()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"DragStartedEventArgs factory.");
            wrl::ComPtr<abi_primitives::IDragStartedEventArgsFactory> startedFactory;
            VERIFY_SUCCEEDED(::RoGetActivationFactory(
                wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Controls.Primitives.DragStartedEventArgs").Get(),
                IID_PPV_ARGS(&startedFactory)));
            VERIFY_IS_NOT_NULL(startedFactory.Get());

            {
                wrl::ComPtr<IInspectable> inner;
                VERIFY_ARE_EQUAL(E_INVALIDARG, startedFactory->CreateInstanceWithHorizontalOffsetAndVerticalOffset(
                    1.0, 2.0, nullptr, &inner, nullptr));
                VERIFY_IS_NULL(inner.Get());
            }
            {
                auto outer = ref new CoverageDragArgsAggregationOuter();
                wrl::ComPtr<abi_primitives::IDragStartedEventArgs> instance;
                VERIFY_ARE_EQUAL(E_UNEXPECTED, startedFactory->CreateInstanceWithHorizontalOffsetAndVerticalOffset(
                    1.0, 2.0, reinterpret_cast<IInspectable*>(outer), nullptr, &instance));
                VERIFY_IS_NULL(instance.Get());
            }

            wrl::ComPtr<abi_primitives::IDragStartedEventArgs> started;
            {
                wrl::ComPtr<IInspectable> inner;
                VERIFY_SUCCEEDED(startedFactory->CreateInstanceWithHorizontalOffsetAndVerticalOffset(
                    12.5, -4.75, nullptr, &inner, &started));
                VERIFY_IS_NOT_NULL(inner.Get());
                VERIFY_IS_NOT_NULL(started.Get());
                // Without an outer object, the inner object is the instance.
                VERIFY_ARE_EQUAL(GetIdentity(inner.Get()), GetIdentity(started.Get()));
            }

            DOUBLE horizontalOffset = 0.0;
            DOUBLE verticalOffset = 0.0;
            VERIFY_SUCCEEDED(started->get_HorizontalOffset(&horizontalOffset));
            VERIFY_SUCCEEDED(started->get_VerticalOffset(&verticalOffset));
            VERIFY_ARE_EQUAL(12.5, horizontalOffset);
            VERIFY_ARE_EQUAL(-4.75, verticalOffset);
            VERIFY_ARE_EQUAL(E_INVALIDARG, started->get_HorizontalOffset(nullptr));
            VERIFY_ARE_EQUAL(E_INVALIDARG, started->get_VerticalOffset(nullptr));

            {
                // An instance created without an inner out-pointer is a different, equivalent object.
                wrl::ComPtr<abi_primitives::IDragStartedEventArgs> plain;
                VERIFY_SUCCEEDED(startedFactory->CreateInstanceWithHorizontalOffsetAndVerticalOffset(-0.5, 9.0, nullptr, nullptr, &plain));
                VERIFY_ARE_NOT_EQUAL(GetIdentity(plain.Get()), GetIdentity(started.Get()));
                VERIFY_SUCCEEDED(plain->get_HorizontalOffset(&horizontalOffset));
                VERIFY_SUCCEEDED(plain->get_VerticalOffset(&verticalOffset));
                VERIFY_ARE_EQUAL(-0.5, horizontalOffset);
                VERIFY_ARE_EQUAL(9.0, verticalOffset);
            }

            VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Controls.Primitives.DragStartedEventArgs"), GetRuntimeClassName(started.Get()));
            const auto startedIids = GetIids(started.Get());
            VERIFY_IS_TRUE(ContainsIid(startedIids, __uuidof(abi_primitives::IDragStartedEventArgs)));
            VERIFY_IS_FALSE(ContainsIid(startedIids, __uuidof(abi_primitives::IDragDeltaEventArgs)));
            VerifyEveryReportedIidIsImplemented(started.Get(), startedIids);

            const auto startedFactoryIids = GetIids(startedFactory.Get());
            VERIFY_IS_TRUE(ContainsIid(startedFactoryIids, __uuidof(abi_primitives::IDragStartedEventArgsFactory)));
            VerifyEveryReportedIidIsImplemented(startedFactory.Get(), startedFactoryIids);

            LOG_OUTPUT(L"DragDeltaEventArgs factory.");
            wrl::ComPtr<abi_primitives::IDragDeltaEventArgsFactory> deltaFactory;
            VERIFY_SUCCEEDED(::RoGetActivationFactory(
                wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Controls.Primitives.DragDeltaEventArgs").Get(),
                IID_PPV_ARGS(&deltaFactory)));
            VERIFY_IS_NOT_NULL(deltaFactory.Get());

            {
                wrl::ComPtr<IInspectable> inner;
                VERIFY_ARE_EQUAL(E_INVALIDARG, deltaFactory->CreateInstanceWithHorizontalChangeAndVerticalChange(
                    1.0, 2.0, nullptr, &inner, nullptr));
                VERIFY_IS_NULL(inner.Get());
            }
            {
                auto outer = ref new CoverageDragArgsAggregationOuter();
                wrl::ComPtr<abi_primitives::IDragDeltaEventArgs> instance;
                VERIFY_ARE_EQUAL(E_UNEXPECTED, deltaFactory->CreateInstanceWithHorizontalChangeAndVerticalChange(
                    1.0, 2.0, reinterpret_cast<IInspectable*>(outer), nullptr, &instance));
                VERIFY_IS_NULL(instance.Get());
            }

            wrl::ComPtr<abi_primitives::IDragDeltaEventArgs> delta;
            {
                wrl::ComPtr<IInspectable> inner;
                VERIFY_SUCCEEDED(deltaFactory->CreateInstanceWithHorizontalChangeAndVerticalChange(-6.0, 3.5, nullptr, &inner, &delta));
                VERIFY_ARE_EQUAL(GetIdentity(inner.Get()), GetIdentity(delta.Get()));
            }
            DOUBLE horizontalChange = 0.0;
            DOUBLE verticalChange = 0.0;
            VERIFY_SUCCEEDED(delta->get_HorizontalChange(&horizontalChange));
            VERIFY_SUCCEEDED(delta->get_VerticalChange(&verticalChange));
            VERIFY_ARE_EQUAL(-6.0, horizontalChange);
            VERIFY_ARE_EQUAL(3.5, verticalChange);

            VERIFY_ARE_EQUAL(std::wstring(L"Microsoft.UI.Xaml.Controls.Primitives.DragDeltaEventArgs"), GetRuntimeClassName(delta.Get()));
            const auto deltaIids = GetIids(delta.Get());
            VERIFY_IS_TRUE(ContainsIid(deltaIids, __uuidof(abi_primitives::IDragDeltaEventArgs)));
            VERIFY_IS_FALSE(ContainsIid(deltaIids, __uuidof(abi_primitives::IDragStartedEventArgs)));
            VerifyEveryReportedIidIsImplemented(delta.Get(), deltaIids);

            const auto deltaFactoryIids = GetIids(deltaFactory.Get());
            VERIFY_IS_TRUE(ContainsIid(deltaFactoryIids, __uuidof(abi_primitives::IDragDeltaEventArgsFactory)));
            VERIFY_IS_FALSE(ContainsIid(deltaFactoryIids, __uuidof(abi_primitives::IDragStartedEventArgsFactory)));
            VerifyEveryReportedIidIsImplemented(deltaFactory.Get(), deltaFactoryIids);
        });
    }

    void ThumbDragEventArgsCoverageIntegrationTests::DragStartedAndDeltaEventArgsRejectCrossThreadAccess()
    {
        TestCleanupWrapper cleanup;

        xaml_primitives::DragStartedEventArgs^ started = nullptr;
        xaml_primitives::DragDeltaEventArgs^ delta = nullptr;
        wrl::ComPtr<abi_primitives::IDragStartedEventArgs> abiStarted;
        DWORD uiThreadId = 0;

        RunOnUIThread([&]()
        {
            uiThreadId = ::GetCurrentThreadId();
            started = ref new xaml_primitives::DragStartedEventArgs(21.5, -8.25);
            delta = ref new xaml_primitives::DragDeltaEventArgs(-2.0, 5.5);
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(started)->QueryInterface(IID_PPV_ARGS(&abiStarted)));
        });

        // The test body runs on a thread other than the UI thread that created the args.
        VERIFY_ARE_NOT_EQUAL(uiThreadId, ::GetCurrentThreadId());

        VERIFY_THROWS_SPECIFIC_WINRT((void)started->HorizontalOffset, Platform::Exception^,
            [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
        VERIFY_THROWS_SPECIFIC_WINRT((void)started->VerticalOffset, Platform::Exception^,
            [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
        VERIFY_THROWS_SPECIFIC_WINRT((void)delta->HorizontalChange, Platform::Exception^,
            [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });
        VERIFY_THROWS_SPECIFIC_WINRT((void)delta->VerticalChange, Platform::Exception^,
            [](Platform::Exception^ ex) { return ex->HResult == RPC_E_WRONG_THREAD; });

        // The ABI getters report the same wrong-thread failure.
        DOUBLE horizontalOffset = 0.0;
        DOUBLE verticalOffset = 0.0;
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, abiStarted->get_HorizontalOffset(&horizontalOffset));
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, abiStarted->get_VerticalOffset(&verticalOffset));

        // The failed reads leave the objects intact for their own thread.
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(21.5, started->HorizontalOffset);
            VERIFY_ARE_EQUAL(-8.25, started->VerticalOffset);
            VERIFY_ARE_EQUAL(-2.0, delta->HorizontalChange);
            VERIFY_ARE_EQUAL(5.5, delta->VerticalChange);

            abiStarted.Reset();
            started = nullptr;
            delta = nullptr;
        });
    }

    void ThumbDragEventArgsCoverageIntegrationTests::ThumbMouseDragReportsStartPointInParentCoordinates()
    {
        TestCleanupWrapper cleanup;

        xaml_primitives::Thumb^ thumb = nullptr;
        xaml_controls::Canvas^ canvas = nullptr;

        RunOnUIThread([&]()
        {
            auto root = ref new xaml_controls::Grid();
            root->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::White);

            // The Thumb's parent is offset inside the window so that parent coordinates differ from window coordinates.
            canvas = ref new xaml_controls::Canvas();
            canvas->Width = 400;
            canvas->Height = 400;
            canvas->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            canvas->VerticalAlignment = xaml::VerticalAlignment::Top;
            canvas->Margin = xaml::ThicknessHelper::FromLengths(30, 20, 0, 0);
            canvas->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::LightGray);

            thumb = ref new xaml_primitives::Thumb();
            thumb->Width = 80;
            thumb->Height = 60;
            thumb->Background = ref new xaml_media::SolidColorBrush(Microsoft::UI::Colors::Blue);
            xaml_controls::Canvas::SetLeft(thumb, 100);
            xaml_controls::Canvas::SetTop(thumb, 50);

            canvas->Children->Append(thumb);
            root->Children->Append(canvas);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        uintptr_t thumbIdentity = 0;
        RunOnUIThread([&]()
        {
            thumbIdentity = GetIdentity(thumb);
        });

        // Press points relative to the Thumb's center (40, 30): the center itself, and a point up-left of it.
        const std::pair<int, int> pressOffsets[] = { { 0, 0 }, { -25, -18 } };

        for (const auto& press : pressOffsets)
        {
            auto observation = std::make_shared<DragStartObservation>();
            auto startedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragStarted);
            auto completedRegistration = CreateSafeEventRegistration(xaml_primitives::Thumb, DragCompleted);

            startedRegistration.Attach(thumb, ref new xaml_primitives::DragStartedEventHandler(
                [observation, thumbIdentity](Platform::Object^ sender, xaml_primitives::DragStartedEventArgs^ args)
                {
                    ++observation->startedCount;
                    observation->horizontalOffset = args->HorizontalOffset;
                    observation->verticalOffset = args->VerticalOffset;
                    observation->senderIsThumb = (GetIdentity(sender) == thumbIdentity);
                }));
            completedRegistration.Attach(thumb, ref new xaml_primitives::DragCompletedEventHandler(
                [observation](Platform::Object^, xaml_primitives::DragCompletedEventArgs^)
                {
                    ++observation->completedCount;
                    observation->completedEvent->Set();
                }));

            // The expected start point is the press point expressed in the Canvas (the Thumb's parent).
            wf::Point expected{};
            RunOnUIThread([&]()
            {
                auto toParent = thumb->TransformToVisual(canvas);
                expected = toParent->TransformPoint(wf::Point{
                    static_cast<float>(thumb->ActualWidth / 2 + press.first),
                    static_cast<float>(thumb->ActualHeight / 2 + press.second) });
            });
            LOG_OUTPUT(L"Pressing at (%d, %d) from the Thumb center; expected DragStarted offsets (%f, %f).",
                press.first, press.second, expected.X, expected.Y);

            TestServices::InputHelper->MouseButtonDown(thumb, press.first, press.second, MouseButton::Left);
            auto mouseReleaseGuard = ReleaseMouseOnExit(thumb);
            TestServices::WindowHelper->WaitForIdle();

            TestServices::InputHelper->MoveMouse(thumb, press.first + 30, press.second + 20);
            TestServices::WindowHelper->WaitForIdle();

            TestServices::InputHelper->MouseButtonUp(thumb, press.first + 30, press.second + 20, MouseButton::Left);
            mouseReleaseGuard.release();
            observation->completedEvent->WaitForDefault();
            TestServices::WindowHelper->WaitForIdle();

            startedRegistration.Detach();
            completedRegistration.Detach();

            LOG_OUTPUT(L"DragStarted: HorizontalOffset=%f VerticalOffset=%f", observation->horizontalOffset, observation->verticalOffset);
            VERIFY_ARE_EQUAL(1, observation->startedCount);
            VERIFY_ARE_EQUAL(1, observation->completedCount);
            VERIFY_IS_TRUE(observation->senderIsThumb);
            VERIFY_IS_LESS_THAN(std::abs(observation->horizontalOffset - expected.X), c_pointerRoundingTolerance);
            VERIFY_IS_LESS_THAN(std::abs(observation->verticalOffset - expected.Y), c_pointerRoundingTolerance);

            // The offsets are in the parent's coordinate space, not the Thumb's own space.
            VERIFY_IS_GREATER_THAN(observation->horizontalOffset, 100.0);
            VERIFY_IS_GREATER_THAN(observation->verticalOffset, 50.0);
        }
    }

} } } } } } }
