// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "CoreCollectionIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <ThreadingAssertOverride.h>
#include <xcperrorresource.h>
#include <thread>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Collections {

    namespace
    {
        void VerifyDoubles(xaml_media::DoubleCollection^ collection, std::initializer_list<double> expected)
        {
            VERIFY_ARE_EQUAL(static_cast<unsigned int>(expected.size()), collection->Size);
            unsigned int index = 0;
            for (double value : expected)
            {
                VERIFY_ARE_EQUAL(value, collection->GetAt(index));
                ++index;
            }
        }

        xaml_media::DoubleCollection^ MakeDoubles(std::initializer_list<double> values)
        {
            auto collection = ref new xaml_media::DoubleCollection();
            for (double value : values)
            {
                collection->Append(value);
            }
            return collection;
        }

        bool AreSameObject(Platform::Object^ a, Platform::Object^ b)
        {
            if (a == nullptr || b == nullptr)
            {
                return a == nullptr && b == nullptr;
            }

            Microsoft::WRL::ComPtr<IUnknown> unknownA;
            Microsoft::WRL::ComPtr<IUnknown> unknownB;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(a)->QueryInterface(IID_PPV_ARGS(&unknownA)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(b)->QueryInterface(IID_PPV_ARGS(&unknownB)));
            return unknownA.Get() == unknownB.Get();
        }

        struct VectorChange
        {
            wfc::CollectionChange change;
            unsigned int index;
        };

        // Records VectorChanged notifications. The handler holds the log through a shared_ptr.
        std::shared_ptr<std::vector<VectorChange>> RecordVectorChanges(xaml::DependencyObjectCollection^ collection)
        {
            auto log = std::make_shared<std::vector<VectorChange>>();
            collection->VectorChanged += ref new wfc::VectorChangedEventHandler<xaml::DependencyObject^>(
                [log](wfc::IObservableVector<xaml::DependencyObject^>^, wfc::IVectorChangedEventArgs^ args)
                {
                    log->push_back({ args->CollectionChange, args->Index });
                });
            return log;
        }

        // Runs an operation that must fail with a WinRT exception. Returns the HRESULT, or S_OK if it did not throw.
        template <typename TOperation>
        HRESULT CaptureFailure(TOperation&& operation)
        {
            try
            {
                operation();
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"  operation failed with HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                return e->HResult;
            }
            return S_OK;
        }
    }

    namespace CoreCollectionTestTypes
    {
        // Once armed, appends a Border to its parent panel's Children from MeasureOverride and records the result.
        ref class AppendDuringMeasureElement sealed : public xaml::FrameworkElement
        {
        internal:
            AppendDuringMeasureElement() : armed(false), attempted(false), appendHr(S_OK) {}

            bool armed;
            bool attempted;
            HRESULT appendHr;

        protected:
            virtual wf::Size MeasureOverride(wf::Size /* availableSize */) override
            {
                if (armed)
                {
                    armed = false;
                    attempted = true;
                    appendHr = CaptureFailure([this]()
                    {
                        safe_cast<xaml_controls::Panel^>(xaml_media::VisualTreeHelper::GetParent(this))->Children->Append(ref new xaml_controls::Border());
                    });
                }
                return wf::Size(10.0f, 10.0f);
            }
        };
    }

    bool CoreCollectionIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool CoreCollectionIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool CoreCollectionIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void CoreCollectionIntegrationTests::DoubleCollectionInsertAtSizeAppends()
    {
        TestCleanupWrapper cleanup;

        // Only InsertAt(Size) is exercised. CDoubleCollection::Insert redirects it to Append with the converted value,
        // but stores the unconverted input value for indexes before the end (asserts on chk builds); in-range InsertAt
        // legs are omitted until that is fixed.
        RunOnUIThread([]()
        {
            auto collection = MakeDoubles({ 2.0, 4.0 });

            LOG_OUTPUT(L"InsertAt(Size) appends after the existing values.");
            collection->InsertAt(collection->Size, 8.25);
            VerifyDoubles(collection, { 2.0, 4.0, 8.25 });
            collection->InsertAt(3, -1.5);
            VerifyDoubles(collection, { 2.0, 4.0, 8.25, -1.5 });

            LOG_OUTPUT(L"InsertAt(0) on an empty collection.");
            auto empty = ref new xaml_media::DoubleCollection();
            empty->InsertAt(0, -0.5);
            VerifyDoubles(empty, { -0.5 });
        });
    }

    void CoreCollectionIntegrationTests::DoubleCollectionRemoveAtAndRemoveAtEnd()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto collection = MakeDoubles({ 1.0, 2.0, 3.0, 4.0, 5.0 });

            collection->RemoveAt(0);
            VerifyDoubles(collection, { 2.0, 3.0, 4.0, 5.0 });

            collection->RemoveAt(1);
            VerifyDoubles(collection, { 2.0, 4.0, 5.0 });

            collection->RemoveAtEnd();
            VerifyDoubles(collection, { 2.0, 4.0 });

            // In-range SetAt is implemented as InsertAt(index) + RemoveAt(index + 1), and CDoubleCollection::Insert stores
            // the unconverted input value for indexes before the end (asserts on chk builds); in-range SetAt legs are
            // omitted until that is fixed, so only the out-of-range SetAt (rejected before any insert) is exercised.
            LOG_OUTPUT(L"RemoveAt and SetAt at the end fail and leave the collection unchanged.");
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([collection]() { collection->RemoveAt(2); }));
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([collection]() { collection->SetAt(2, 1.0); }));
            VerifyDoubles(collection, { 2.0, 4.0 });

            LOG_OUTPUT(L"Removing every value, then RemoveAtEnd on the empty collection fails.");
            collection->RemoveAt(0);
            collection->RemoveAtEnd();
            VerifyDoubles(collection, {});
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([collection]() { collection->RemoveAtEnd(); }));
            VerifyDoubles(collection, {});
        });
    }

    void CoreCollectionIntegrationTests::DoubleCollectionGetAtAndIndexOf()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto collection = MakeDoubles({ 0.25, 7.0, 0.25, -3.5 });
            VerifyDoubles(collection, { 0.25, 7.0, 0.25, -3.5 });

            unsigned int index = 99;
            VERIFY_IS_TRUE(collection->IndexOf(7.0, &index));
            VERIFY_ARE_EQUAL(1u, index);

            LOG_OUTPUT(L"IndexOf reports the first of two equal values.");
            index = 99;
            VERIFY_IS_TRUE(collection->IndexOf(0.25, &index));
            VERIFY_ARE_EQUAL(0u, index);

            index = 99;
            VERIFY_IS_TRUE(collection->IndexOf(-3.5, &index));
            VERIFY_ARE_EQUAL(3u, index);

            LOG_OUTPUT(L"IndexOf of an absent value reports not found.");
            VERIFY_IS_FALSE(collection->IndexOf(7.5, &index));
            VERIFY_IS_FALSE(collection->IndexOf(0.0, &index));

            LOG_OUTPUT(L"IndexOf on an empty collection reports not found.");
            VERIFY_IS_FALSE((ref new xaml_media::DoubleCollection())->IndexOf(0.0, &index));
        });
    }

    void CoreCollectionIntegrationTests::DoubleCollectionGetAtPastEndFails()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto collection = MakeDoubles({ 1.5, 2.5 });

            HRESULT hr = CaptureFailure([collection]()
            {
                double value = collection->GetAt(2);
                LOG_OUTPUT(L"  GetAt(2) unexpectedly returned %f", value);
            });
            VERIFY_ARE_NOT_EQUAL(S_OK, hr);
            VerifyDoubles(collection, { 1.5, 2.5 });

            hr = CaptureFailure([]()
            {
                double value = (ref new xaml_media::DoubleCollection())->GetAt(0);
                LOG_OUTPUT(L"  GetAt(0) on an empty collection unexpectedly returned %f", value);
            });
            VERIFY_ARE_NOT_EQUAL(S_OK, hr);
        });
    }

    void CoreCollectionIntegrationTests::DoubleCollectionFromStringHandlesWhitespaceAndRejectsGarbage()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto convert = [](Platform::String^ text)
            {
                return safe_cast<xaml_media::DoubleCollection^>(
                    xaml_markup::XamlBindingHelper::ConvertValue(xaml_media::DoubleCollection::typeid, text));
            };

            try
            {
                LOG_OUTPUT(L"Whitespace-only text gives an empty collection.");
                auto whitespace = convert(L"   ");
                VERIFY_IS_NOT_NULL(whitespace);
                VerifyDoubles(whitespace, {});

                LOG_OUTPUT(L"Comma and space separated values parse in order.");
                auto values = convert(L" 1, 2.5  3 ");
                VERIFY_IS_NOT_NULL(values);
                VerifyDoubles(values, { 1.0, 2.5, 3.0 });

                LOG_OUTPUT(L"Element syntax with x:Double items.");
                auto line = safe_cast<xaml_shapes::Line^>(xaml_markup::XamlReader::Load(
                    L"<Line xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"  <Line.StrokeDashArray>"
                    L"    <DoubleCollection>"
                    L"      <x:Double>2</x:Double>"
                    L"      <x:Double>0.5</x:Double>"
                    L"    </DoubleCollection>"
                    L"  </Line.StrokeDashArray>"
                    L"</Line>"));
                VerifyDoubles(line->StrokeDashArray, { 2.0, 0.5 });
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Unexpected exception HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                VERIFY_FAIL(L"Valid double collection text must convert.");
            }

            LOG_OUTPUT(L"Text that is not a list of numbers is rejected.");
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([convert]() { convert(L","); }));
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([convert]() { convert(L"1 x"); }));
        });
    }

    void CoreCollectionIntegrationTests::DependencyObjectCollectionSetAtReplacesItemAndRaisesItemChanged()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto collection = ref new xaml::DependencyObjectCollection();
            auto first = ref new xaml_media::SolidColorBrush();
            auto middle = ref new xaml_media::SolidColorBrush();
            auto last = ref new xaml_media::SolidColorBrush();
            collection->Append(first);
            collection->Append(middle);
            collection->Append(last);

            auto log = RecordVectorChanges(collection);

            LOG_OUTPUT(L"SetAt(0) replaces the first item.");
            auto replacementFirst = ref new xaml_controls::Border();
            collection->SetAt(0, replacementFirst);
            VERIFY_ARE_EQUAL(3u, collection->Size);
            VERIFY_IS_TRUE(AreSameObject(replacementFirst, collection->GetAt(0)));
            VERIFY_IS_TRUE(AreSameObject(middle, collection->GetAt(1)));
            VERIFY_IS_TRUE(AreSameObject(last, collection->GetAt(2)));
            unsigned int index = 0;
            VERIFY_IS_FALSE(collection->IndexOf(first, &index));
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(log->size()));
            VERIFY_ARE_EQUAL(wfc::CollectionChange::ItemChanged, log->at(0).change);
            VERIFY_ARE_EQUAL(0u, log->at(0).index);

            LOG_OUTPUT(L"SetAt(Size - 1) replaces the last item.");
            auto replacementLast = ref new xaml_media::LinearGradientBrush();
            collection->SetAt(2, replacementLast);
            VERIFY_ARE_EQUAL(3u, collection->Size);
            VERIFY_IS_TRUE(AreSameObject(replacementFirst, collection->GetAt(0)));
            VERIFY_IS_TRUE(AreSameObject(middle, collection->GetAt(1)));
            VERIFY_IS_TRUE(AreSameObject(replacementLast, collection->GetAt(2)));
            VERIFY_IS_FALSE(collection->IndexOf(last, &index));
            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(log->size()));
            VERIFY_ARE_EQUAL(wfc::CollectionChange::ItemChanged, log->at(1).change);
            VERIFY_ARE_EQUAL(2u, log->at(1).index);

            LOG_OUTPUT(L"The replaced items can be added to another collection.");
            auto other = ref new xaml::DependencyObjectCollection();
            other->Append(first);
            other->Append(last);
            VERIFY_ARE_EQUAL(2u, other->Size);
        });
    }

    void CoreCollectionIntegrationTests::DependencyObjectCollectionRejectsNullAndAssociatedItems()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto collection = ref new xaml::DependencyObjectCollection();
            auto first = ref new xaml_media::SolidColorBrush();
            auto second = ref new xaml_media::SolidColorBrush();
            collection->Append(first);
            collection->Append(second);
            auto log = RecordVectorChanges(collection);

            auto verifyUnchanged = [collection, first, second, log]()
            {
                VERIFY_ARE_EQUAL(2u, collection->Size);
                VERIFY_IS_TRUE(AreSameObject(first, collection->GetAt(0)));
                VERIFY_IS_TRUE(AreSameObject(second, collection->GetAt(1)));
                VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(log->size()));
            };

            LOG_OUTPUT(L"SetAt with a null item is rejected.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureFailure([collection]() { collection->SetAt(1, nullptr); }));
            verifyUnchanged();

            LOG_OUTPUT(L"InsertAt with a null item is rejected.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureFailure([collection]() { collection->InsertAt(0, nullptr); }));
            verifyUnchanged();

            LOG_OUTPUT(L"SetAt with an element that is the child of a panel is rejected.");
            auto panel = ref new xaml_controls::Grid();
            auto child = ref new xaml_controls::Button();
            panel->Children->Append(child);
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureFailure([collection, child]() { collection->SetAt(0, child); }));
            verifyUnchanged();
            LOG_OUTPUT(L"The child stays in the panel's Children.");
            VERIFY_ARE_EQUAL(1u, panel->Children->Size);
            VERIFY_IS_TRUE(AreSameObject(child, panel->Children->GetAt(0)));

            LOG_OUTPUT(L"SetAt past the end is rejected.");
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([collection]() { collection->SetAt(2, ref new xaml_media::SolidColorBrush()); }));
            verifyUnchanged();

            LOG_OUTPUT(L"InsertAt past the end (index > Size) is rejected with E_INVALIDARG.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureFailure([collection]() { collection->InsertAt(3, ref new xaml_media::SolidColorBrush()); }));
            verifyUnchanged();

            LOG_OUTPUT(L"RemoveAt at index == Size is rejected with E_INVALIDARG.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureFailure([collection]() { collection->RemoveAt(2); }));
            verifyUnchanged();
        });
    }

    void CoreCollectionIntegrationTests::DependencyObjectCollectionHoldsEasingFunctionItems()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto owner = ref new xaml_controls::Border();
            auto collection = ref new xaml::DependencyObjectCollection();
            owner->Tag = collection;

            auto cubic = ref new xaml_animation::CubicEase();
            auto back = ref new xaml_animation::BackEase();
            back->Amplitude = 0.5;

            collection->Append(cubic);
            collection->InsertAt(0, back);
            VERIFY_ARE_EQUAL(2u, collection->Size);
            VERIFY_IS_TRUE(AreSameObject(back, collection->GetAt(0)));
            VERIFY_IS_TRUE(AreSameObject(cubic, collection->GetAt(1)));
            VERIFY_ARE_EQUAL(0.5, safe_cast<xaml_animation::BackEase^>(collection->GetAt(0))->Amplitude);

            collection->RemoveAt(0);
            VERIFY_ARE_EQUAL(1u, collection->Size);
            VERIFY_IS_TRUE(AreSameObject(cubic, collection->GetAt(0)));
            collection->Clear();
            VERIFY_ARE_EQUAL(0u, collection->Size);

            LOG_OUTPUT(L"The removed easing functions are still usable by animations.");
            auto animation = ref new xaml_animation::DoubleAnimation();
            animation->EasingFunction = back;
            VERIFY_IS_TRUE(AreSameObject(back, animation->EasingFunction));
            VERIFY_ARE_EQUAL(0.5, back->Amplitude);
            VERIFY_ARE_EQUAL(0.0, cubic->Ease(0.0));
            VERIFY_ARE_EQUAL(1.0, cubic->Ease(1.0));
        });
    }

    void CoreCollectionIntegrationTests::ChildCollectionsRejectParentedElementsAndCycles()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto firstParent = ref new xaml_controls::Grid();
            auto secondParent = ref new xaml_controls::Grid();
            auto child = ref new xaml_controls::Button();
            firstParent->Children->Append(child);
            secondParent->Children->Append(ref new xaml_controls::Border());

            LOG_OUTPUT(L"Inserting an element that already has a parent fails.");
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([secondParent, child]() { secondParent->Children->InsertAt(0, child); }));
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([secondParent, child]() { secondParent->Children->Append(child); }));
            LOG_OUTPUT(L"The child stays in the first parent's Children and is not added to the second parent's Children.");
            VERIFY_ARE_EQUAL(1u, firstParent->Children->Size);
            VERIFY_IS_TRUE(AreSameObject(child, firstParent->Children->GetAt(0)));
            VERIFY_ARE_EQUAL(1u, secondParent->Children->Size);
            unsigned int index = 99;
            VERIFY_IS_FALSE(secondParent->Children->IndexOf(child, &index));

            LOG_OUTPUT(L"Inserting an ancestor of the collection owner fails.");
            auto outer = ref new xaml_controls::Grid();
            auto inner = ref new xaml_controls::Grid();
            outer->Children->Append(inner);
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([outer, inner]() { inner->Children->InsertAt(0, outer); }));
            VERIFY_ARE_EQUAL(0u, inner->Children->Size);
            VERIFY_ARE_EQUAL(1u, outer->Children->Size);
            VERIFY_IS_TRUE(AreSameObject(inner, outer->Children->GetAt(0)));

            LOG_OUTPUT(L"Inserting a DependencyObjectCollection into itself fails.");
            auto collection = ref new xaml::DependencyObjectCollection();
            collection->Append(ref new xaml_media::SolidColorBrush());
            VERIFY_ARE_NOT_EQUAL(S_OK, CaptureFailure([collection]() { collection->InsertAt(0, collection); }));
            VERIFY_ARE_EQUAL(1u, collection->Size);
        });
    }

    void CoreCollectionIntegrationTests::EasingFunctionInCollectionResolvesBindingThroughOwner()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Grid^ owner = nullptr;
        xaml_animation::BackEase^ ease = nullptr;

        // An easing function has no parent of its own. When it is added to a DependencyObjectCollection, the collection
        // gives it an inheritance context, so a {Binding} without a source on one of its properties resolves against the
        // DataContext of the element that owns the collection.
        RunOnUIThread([&]()
        {
            auto source = ref new xaml_controls::Border();
            source->Tag = 0.75;
            owner = ref new xaml_controls::Grid();
            owner->DataContext = source;
            auto collection = ref new xaml::DependencyObjectCollection();
            owner->Tag = collection;
            TestServices::WindowHelper->WindowContent = owner;

            ease = ref new xaml_animation::BackEase();
            VERIFY_ARE_EQUAL(1.0, ease->Amplitude);
            collection->Append(ease);

            auto binding = ref new xaml_data::Binding();
            binding->Path = ref new xaml::PropertyPath(L"Tag");
            xaml_data::BindingOperations::SetBinding(ease, xaml_animation::BackEase::AmplitudeProperty, binding);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            if (ease == nullptr)
            {
                VERIFY_FAIL(L"Setup did not create the easing function.");
                return;
            }
            LOG_OUTPUT(L"Amplitude after the binding resolved through the collection owner: %f", ease->Amplitude);
            VERIFY_ARE_EQUAL(0.75, ease->Amplitude);
        });
    }

    void CoreCollectionIntegrationTests::BindingToCollectionCountReadsItemCount()
    {
        TestCleanupWrapper cleanup;
        xaml_media::DoubleCollection^ values = nullptr;
        xaml_controls::TextBlock^ valuesCount = nullptr;
        xaml_controls::TextBlock^ childrenCount = nullptr;
        xaml_controls::TextBlock^ unknownPath = nullptr;
        HRESULT setupHr = E_FAIL;
        // Release the XAML objects on the UI thread on every path, also after a failed check.
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { values = nullptr; valuesCount = nullptr; childrenCount = nullptr; unknownPath = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the binding test objects failed.");
            }
        });

        auto bind = [](xaml_controls::TextBlock^ target, Platform::Object^ source, Platform::String^ path)
        {
            auto binding = ref new xaml_data::Binding();
            binding->Source = source;
            binding->Path = ref new xaml::PropertyPath(path);
            binding->FallbackValue = ref new Platform::String(L"fallback");
            xaml_data::BindingOperations::SetBinding(target, xaml_controls::TextBlock::TextProperty, binding);
        };

        RunOnUIThread([&]()
        {
            setupHr = CaptureFailure([&]()
            {
                values = MakeDoubles({ 1.0, 2.0, 3.0 });
                auto panel = ref new xaml_controls::StackPanel();
                valuesCount = ref new xaml_controls::TextBlock();
                childrenCount = ref new xaml_controls::TextBlock();
                unknownPath = ref new xaml_controls::TextBlock();
                panel->Children->Append(valuesCount);
                panel->Children->Append(childrenCount);
                panel->Children->Append(unknownPath);
                bind(valuesCount, values, L"Count");
                bind(childrenCount, panel->Children, L"Count");
                bind(unknownPath, values, L"NoSuchProperty");
                TestServices::WindowHelper->WindowContent = panel;
            });
        });
        VERIFY_ARE_EQUAL(S_OK, setupHr);
        TestServices::WindowHelper->WaitForIdle();

        std::wstring valuesText, childrenText, unknownText, valuesTextAfterAppend;
        HRESULT appendHr = E_FAIL;
        RunOnUIThread([&]()
        {
            valuesText = valuesCount->Text->Data();
            childrenText = childrenCount->Text->Data();
            unknownText = unknownPath->Text->Data();
            appendHr = CaptureFailure([&]()
            {
                values->Append(4.0);
                bind(valuesCount, values, L"Count");
            });
            valuesTextAfterAppend = valuesCount->Text->Data();
        });

        LOG_OUTPUT(L"Count reads %s, %s; unknown path reads '%s'.", valuesText.c_str(), childrenText.c_str(), unknownText.c_str());
        VERIFY_IS_TRUE(valuesText == L"3");
        VERIFY_IS_TRUE(childrenText == L"3");
        VERIFY_IS_TRUE(unknownText == L"fallback");

        LOG_OUTPUT(L"A binding applied after an Append reads the new count.");
        VERIFY_ARE_EQUAL(S_OK, appendHr);
        VERIFY_IS_TRUE(valuesTextAfterAppend == L"4");
    }

    void CoreCollectionIntegrationTests::AppendingObjectFromAnotherXamlThreadFails()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        // Shared with the second XAML thread, which runs the appends; the transform belongs to the test's XAML thread.
        struct ForeignThreadState
        {
            wil::unique_event finished{ wil::EventOptions::ManualReset };
            HRESULT hr = E_FAIL;
            HRESULT foreignHr = S_OK;
            HRESULT localHr = E_FAIL;
            unsigned int sizeAfterForeign = 0;
            unsigned int sizeAfterLocal = 0;
            unsigned int localIndex = 99;
            xaml_media::TranslateTransform^ transform = nullptr;
        };
        auto state = std::make_shared<ForeignThreadState>();

        // Debug builds assert when an object is AddRef'ed off its own thread; the product check under test comes later.
        ThreadingAssertOverride threadingAssertOverride;
        RunOnUIThread([&]() { state->transform = ref new xaml_media::TranslateTransform(); });

        std::thread secondXamlThread([state]()
        {
            HRESULT hr = ::RoInitialize(RO_INIT_SINGLETHREADED);
            if (SUCCEEDED(hr))
            {
                try
                {
                    auto controller = Microsoft::UI::Dispatching::DispatcherQueueController::CreateOnCurrentThread();
                    auto manager = Microsoft::UI::Xaml::Hosting::WindowsXamlManager::InitializeForCurrentThread();
                    {
                        auto group = ref new xaml_media::TransformGroup();
                        group->Children->Append(ref new xaml_media::ScaleTransform());
                        state->foreignHr = CaptureFailure([&]() { group->Children->Append(state->transform); });
                        state->sizeAfterForeign = group->Children->Size;

                        auto local = ref new xaml_media::TranslateTransform();
                        state->localHr = CaptureFailure([&]() { group->Children->Append(local); });
                        state->sizeAfterLocal = group->Children->Size;
                        group->Children->IndexOf(local, &state->localIndex);
                    }
                    manager = nullptr;
                    controller->ShutdownQueue();
                }
                catch (Platform::Exception^ e)
                {
                    hr = e->HResult;
                }
                ::RoUninitialize();
            }
            state->hr = hr;
            state->finished.SetEvent();
        });

        if (!state->finished.wait(60000))
        {
            // The second XAML thread may still use the transform; releasing the threading assert override, the
            // transform or the XAML context while it runs is unsafe, so end this test's isolated host instead.
            WEX::Logging::Log::Error(L"The second XAML thread did not finish; terminating the test host.");
            ::TerminateProcess(::GetCurrentProcess(), static_cast<UINT>(HRESULT_FROM_WIN32(ERROR_TIMEOUT)));
        }
        secondXamlThread.join();
        RunOnUIThread([state]() { state->transform = nullptr; });

        VERIFY_ARE_EQUAL(S_OK, state->hr);
        LOG_OUTPUT(L"Appending the transform of the test's XAML thread on the second XAML thread fails.");
        VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, state->foreignHr);
        VERIFY_ARE_EQUAL(1u, state->sizeAfterForeign);
        LOG_OUTPUT(L"Appending a transform created on the second XAML thread succeeds.");
        VERIFY_ARE_EQUAL(S_OK, state->localHr);
        VERIFY_ARE_EQUAL(2u, state->sizeAfterLocal);
        VERIFY_ARE_EQUAL(1u, state->localIndex);
    }

    void CoreCollectionIntegrationTests::ChildCollectionModifiedDuringMeasureFails()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;
        xaml_controls::Grid^ panel = nullptr;
        CoreCollectionTestTypes::AppendDuringMeasureElement^ child = nullptr;
        // Release the XAML objects on the UI thread on every path, also after a failed check.
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { panel = nullptr; child = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the measure test objects failed.");
            }
        });

        RunOnUIThread([&]()
        {
            panel = ref new xaml_controls::Grid();
            child = ref new CoreCollectionTestTypes::AppendDuringMeasureElement();
            panel->Children->Append(child);
            TestServices::WindowHelper->WindowContent = panel;
        });
        TestServices::WindowHelper->WaitForIdle();

        HRESULT layoutHr = E_FAIL, outsideHr = E_FAIL, appendDuringMeasureHr = S_OK;
        bool attempted = false, childStaysFirst = false;
        unsigned int sizeAfterLayout = 0, sizeAfterOutside = 0;
        RunOnUIThread([&]()
        {
            child->armed = true;
            child->InvalidateMeasure();
            layoutHr = CaptureFailure([&]() { panel->UpdateLayout(); });
            attempted = child->attempted;
            appendDuringMeasureHr = child->appendHr;
            sizeAfterLayout = panel->Children->Size;

            outsideHr = CaptureFailure([&]() { panel->Children->Append(ref new xaml_controls::Border()); });
            sizeAfterOutside = panel->Children->Size;
            childStaysFirst = AreSameObject(child, panel->Children->GetAt(0));
        });

        LOG_OUTPUT(L"The child appends to its parent's Children while the parent measures it.");
        VERIFY_ARE_EQUAL(S_OK, layoutHr);
        VERIFY_IS_TRUE(attempted);
        VERIFY_ARE_EQUAL(static_cast<HRESULT>(E_NER_INVALID_OPERATION), appendDuringMeasureHr);
        VERIFY_ARE_EQUAL(1u, sizeAfterLayout);

        LOG_OUTPUT(L"Outside layout the same append succeeds.");
        VERIFY_ARE_EQUAL(S_OK, outsideHr);
        VERIFY_ARE_EQUAL(2u, sizeAfterOutside);
        VERIFY_IS_TRUE(childStaysFirst);
    }

    void CoreCollectionIntegrationTests::UIElementCollectionMoveValidatesIndexes()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            auto panel = ref new xaml_controls::StackPanel();
            auto a = ref new xaml_controls::Border();
            auto b = ref new xaml_controls::Border();
            auto c = ref new xaml_controls::Border();
            panel->Children->Append(a);
            panel->Children->Append(b);
            panel->Children->Append(c);
            auto children = panel->Children;
            auto verifyOrder = [children](xaml::UIElement^ first, xaml::UIElement^ second, xaml::UIElement^ third)
            {
                VERIFY_ARE_EQUAL(3u, children->Size);
                VERIFY_IS_TRUE(AreSameObject(first, children->GetAt(0)));
                VERIFY_IS_TRUE(AreSameObject(second, children->GetAt(1)));
                VERIFY_IS_TRUE(AreSameObject(third, children->GetAt(2)));
            };

            LOG_OUTPUT(L"An old index equal to Size is rejected.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureFailure([children]() { children->Move(3, 0); }));
            verifyOrder(a, b, c);

            LOG_OUTPUT(L"A new index equal to Size is rejected.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, CaptureFailure([children]() { children->Move(0, 3); }));
            verifyOrder(a, b, c);

            LOG_OUTPUT(L"Moving an element to its own index changes nothing.");
            VERIFY_ARE_EQUAL(S_OK, CaptureFailure([children]() { children->Move(1, 1); }));
            verifyOrder(a, b, c);

            LOG_OUTPUT(L"Valid moves reorder the children.");
            VERIFY_ARE_EQUAL(S_OK, CaptureFailure([children]() { children->Move(0, 2); }));
            verifyOrder(b, c, a);
            VERIFY_ARE_EQUAL(S_OK, CaptureFailure([children]() { children->Move(2, 0); }));
            verifyOrder(a, b, c);
        });
    }

    void CoreCollectionIntegrationTests::ActivatedUIElementCollectionIsEmptyAndOwnerless()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        HRESULT loadHr = E_FAIL;
        bool isCollection = false;
        unsigned int initialSize = 99;
        HRESULT appendHr = S_OK;
        unsigned int sizeAfterAppend = 99;
        RunOnUIThread([&]()
        {
            // Not registered for RoActivateInstance in the test host, but the parser can create it as a root object.
            xaml_controls::UIElementCollection^ collection = nullptr;
            loadHr = CaptureFailure([&]()
            {
                collection = safe_cast<xaml_controls::UIElementCollection^>(xaml_markup::XamlReader::Load(
                    L"<UIElementCollection xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'/>"));
            });
            isCollection = collection != nullptr;
            if (collection != nullptr)
            {
                initialSize = collection->Size;
                LOG_OUTPUT(L"Append on a collection without an owner panel.");
                appendHr = CaptureFailure([collection]() { collection->Append(ref new xaml_controls::Border()); });
                sizeAfterAppend = collection->Size;
            }
        });

        VERIFY_ARE_EQUAL(S_OK, loadHr);
        VERIFY_IS_TRUE(isCollection);
        VERIFY_ARE_EQUAL(0u, initialSize);
        VERIFY_ARE_EQUAL(E_POINTER, appendHr);
        VERIFY_ARE_EQUAL(0u, sizeAfterAppend);
    }

} } } } } }
