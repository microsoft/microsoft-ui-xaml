// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ValueCollectionsCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Collections {

    namespace
    {
        // Leading slots of an ABI IVector<T> vtable, used to call GetView with a null out pointer,
        // which the projection cannot express.
        template <typename T>
        struct __declspec(novtable) IVectorAbiPrefix : public IInspectable
        {
            virtual HRESULT STDMETHODCALLTYPE GetAt(unsigned int index, T* item) = 0;
            virtual HRESULT STDMETHODCALLTYPE get_Size(unsigned int* size) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetView(IInspectable** view) = 0;
        };

        template <typename T>
        HRESULT GetViewWithNullOut(wfc::IVector<T>^ vector)
        {
            return reinterpret_cast<IVectorAbiPrefix<T>*>(vector)->GetView(nullptr);
        }

        typedef std::pair<wfc::CollectionChange, unsigned int> Change;
        typedef std::vector<Change> ChangeList;

        template <typename TFunc>
        HRESULT CaptureHResult(TFunc&& func)
        {
            try
            {
                func();
            }
            catch (Platform::Exception^ e)
            {
                return e->HResult;
            }
            return S_OK;
        }

        bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            if (first == nullptr || second == nullptr)
            {
                return first == nullptr && second == nullptr;
            }
            Microsoft::WRL::ComPtr<IUnknown> firstUnknown;
            Microsoft::WRL::ComPtr<IUnknown> secondUnknown;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstUnknown)));
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondUnknown)));
            return firstUnknown.Get() == secondUnknown.Get();
        }

        // Verifies that GetIids reports every expected IID and that the object answers QueryInterface for each reported IID.
        void VerifyIids(Platform::Object^ object, std::initializer_list<GUID> expected)
        {
            ULONG count = 0;
            IID* iids = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->GetIids(&count, &iids));
            auto freeIids = wil::scope_exit([&]() { ::CoTaskMemFree(iids); });
            const std::vector<GUID> reported(iids, iids + count);
            for (const auto& iid : reported)
            {
                Microsoft::WRL::ComPtr<IUnknown> unknown;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(object)->QueryInterface(iid, reinterpret_cast<void**>(unknown.GetAddressOf())));
            }
            for (const auto& iid : expected)
            {
                VERIFY_IS_TRUE(std::find(reported.begin(), reported.end(), iid) != reported.end());
            }
        }

        template <typename T, typename TCollection>
        std::vector<T> ReadAll(TCollection^ collection)
        {
            std::vector<T> result;
            for (unsigned int i = 0; i < collection->Size; ++i)
            {
                result.push_back(collection->GetAt(i));
            }
            return result;
        }

        // Walks First/Current/MoveNext; after the last item the iterator has no current item and cannot move further.
        template <typename T>
        std::vector<T> Iterate(wfc::IIterable<T>^ iterable)
        {
            std::vector<T> result;
            auto iterator = iterable->First();
            for (bool hasCurrent = iterator->HasCurrent; hasCurrent && result.size() < 100; hasCurrent = iterator->MoveNext())
            {
                result.push_back(iterator->Current);
            }
            VERIFY_IS_FALSE(iterator->HasCurrent);
            VERIFY_IS_FALSE(iterator->MoveNext());
            return result;
        }

        template <typename T, typename TEqual>
        void VerifySequence(const std::vector<T>& expected, const std::vector<T>& actual, TEqual equal)
        {
            VERIFY_ARE_EQUAL(expected.size(), actual.size());
            for (size_t i = 0; i < expected.size() && i < actual.size(); ++i)
            {
                if (!equal(expected[i], actual[i]))
                {
                    VERIFY_FAIL(WEX::Common::String().Format(L"Item %u differs.", static_cast<unsigned int>(i)));
                }
            }
        }

        bool SamePoint(const wf::Point& first, const wf::Point& second)
        {
            return first.X == second.X && first.Y == second.Y;
        }

        bool SameRange(const xaml_docs::TextRange& first, const xaml_docs::TextRange& second)
        {
            return first.StartIndex == second.StartIndex && first.Length == second.Length;
        }

        xaml_docs::TextRange MakeRange(int start, int length)
        {
            xaml_docs::TextRange range;
            range.StartIndex = start;
            range.Length = length;
            return range;
        }

        wf::DateTime MakeDate(WORD year, WORD month, WORD day)
        {
            SYSTEMTIME systemTime = {};
            systemTime.wYear = year;
            systemTime.wMonth = month;
            systemTime.wDay = day;
            systemTime.wHour = 12;
            FILETIME fileTime = {};
            VERIFY_IS_TRUE(!!SystemTimeToFileTime(&systemTime, &fileTime));
            ULARGE_INTEGER ticks = {};
            ticks.LowPart = fileTime.dwLowDateTime;
            ticks.HighPart = fileTime.dwHighDateTime;
            wf::DateTime result;
            result.UniversalTime = static_cast<long long>(ticks.QuadPart);
            return result;
        }

        wfc::VectorChangedEventHandler<float>^ MakeChangeRecorder(std::shared_ptr<ChangeList> changes)
        {
            return ref new wfc::VectorChangedEventHandler<float>(
                [changes](wfc::IObservableVector<float>^, wfc::IVectorChangedEventArgs^ args)
            {
                changes->emplace_back(args->CollectionChange, args->Index);
            });
        }

        // Verifies the exact recorded change sequence, then clears it.
        void VerifyChanges(const std::shared_ptr<ChangeList>& changes, std::initializer_list<Change> expected)
        {
            VERIFY_ARE_EQUAL(expected.size(), changes->size());
            auto actual = changes->begin();
            for (auto it = expected.begin(); it != expected.end() && actual != changes->end(); ++it, ++actual)
            {
                VERIFY_ARE_EQUAL(static_cast<int>(it->first), static_cast<int>(actual->first));
                VERIFY_ARE_EQUAL(it->second, actual->second);
            }
            changes->clear();
        }

        void LoadContent(std::function<xaml::UIElement^()> createContent)
        {
            RunOnUIThread([&]()
            {
                TestServices::WindowHelper->WindowContent = createContent();
            });
            TestServices::WindowHelper->WaitForIdle();
        }

        void LoadEmptyContent()
        {
            LoadContent([]() { return ref new xaml_controls::Grid(); });
        }
    }

    bool ValueCollectionsCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ValueCollectionsCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ValueCollectionsCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void ValueCollectionsCoverageIntegrationTests::PointCollectionVectorAndIteratorContract()
    {
        TestCleanupWrapper cleanup;
        xaml_shapes::Polyline^ polyline = nullptr;
        LoadContent([&]()
        {
            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"  <Polyline Points='0,0 10,5 20,0' Stroke='Black'/>"
                L"</Grid>"));
            polyline = safe_cast<xaml_shapes::Polyline^>(root->Children->GetAt(0));
            return root;
        });

        RunOnUIThread([&]()
        {
            auto points = ref new xaml_media::PointCollection();
            points->Append(wf::Point(1, 2));
            points->Append(wf::Point(3, 4));
            points->InsertAt(0, wf::Point(0, 0));
            points->InsertAt(2, wf::Point(5, 6));
            points->InsertAt(points->Size, wf::Point(9, 9));
            const std::vector<wf::Point> expected = { wf::Point(0, 0), wf::Point(1, 2), wf::Point(5, 6), wf::Point(3, 4), wf::Point(9, 9) };
            VerifySequence(expected, ReadAll<wf::Point>(points), SamePoint);
            VerifySequence(expected, Iterate<wf::Point>(points), SamePoint);

            LOG_OUTPUT(L"IndexOf matches both coordinates.");
            unsigned int index = 99;
            VERIFY_IS_TRUE(points->IndexOf(wf::Point(5, 6), &index));
            VERIFY_ARE_EQUAL(2u, index);
            VERIFY_IS_TRUE(points->IndexOf(wf::Point(9, 9), &index));
            VERIFY_ARE_EQUAL(4u, index);
            VERIFY_IS_FALSE(points->IndexOf(wf::Point(6, 5), &index));
            VERIFY_IS_FALSE(points->IndexOf(wf::Point(5, 7), &index));
            VerifySequence(expected, ReadAll<wf::Point>(points), SamePoint);

            VerifyIids(points->First(), { __uuidof(wfc::IIterator<wf::Point>^) });

            LOG_OUTPUT(L"Points parsed from markup read back in order.");
            VerifySequence({ wf::Point(0, 0), wf::Point(10, 5), wf::Point(20, 0) }, ReadAll<wf::Point>(polyline->Points), SamePoint);
            polyline = nullptr;
        });
    }

    void ValueCollectionsCoverageIntegrationTests::PointCollectionRemovalRemeasuresLivePolyline()
    {
        TestCleanupWrapper cleanup;
        xaml_shapes::Polyline^ polyline = nullptr;
        // Release the Polyline on the UI thread on every path, also after a failed check.
        auto releasePolyline = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]() { polyline = nullptr; });
            }
            catch (...)
            {
                LOG_OUTPUT(L"Releasing the Polyline failed.");
            }
        });
        LoadContent([&]()
        {
            polyline = ref new xaml_shapes::Polyline();
            polyline->HorizontalAlignment = xaml::HorizontalAlignment::Left;
            polyline->VerticalAlignment = xaml::VerticalAlignment::Top;
            polyline->Points->Append(wf::Point(0, 0));
            polyline->Points->Append(wf::Point(100, 0));
            polyline->Points->Append(wf::Point(200, 60));
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(polyline);
            return root;
        });

        RunOnUIThread([&]()
        {
            auto points = polyline->Points;
            // Every change must make the live Polyline measure again; UpdateLayout then reports the new bounds.
            auto verifyLayout = [&](std::initializer_list<wf::Point> expected, float width, float height)
            {
                VerifySequence(std::vector<wf::Point>(expected), ReadAll<wf::Point>(points), SamePoint);
                polyline->UpdateLayout();
                VERIFY_ARE_EQUAL(width, polyline->DesiredSize.Width);
                VERIFY_ARE_EQUAL(height, polyline->DesiredSize.Height);
            };

            verifyLayout({ wf::Point(0, 0), wf::Point(100, 0), wf::Point(200, 60) }, 200.0f, 60.0f);

            LOG_OUTPUT(L"RemoveAt(2) removes the farthest point.");
            points->RemoveAt(2);
            verifyLayout({ wf::Point(0, 0), wf::Point(100, 0) }, 100.0f, 0.0f);

            LOG_OUTPUT(L"RemoveAt past the end fails with E_BOUNDS and keeps the points.");
            VERIFY_ARE_EQUAL(E_BOUNDS, CaptureHResult([points]() { points->RemoveAt(2); }));
            VerifySequence({ wf::Point(0, 0), wf::Point(100, 0) }, ReadAll<wf::Point>(points), SamePoint);

            LOG_OUTPUT(L"Append adds a point at the end.");
            points->Append(wf::Point(150, 10));
            verifyLayout({ wf::Point(0, 0), wf::Point(100, 0), wf::Point(150, 10) }, 150.0f, 10.0f);

            LOG_OUTPUT(L"SetAt replaces the first point.");
            points->SetAt(0, wf::Point(30, 80));
            verifyLayout({ wf::Point(30, 80), wf::Point(100, 0), wf::Point(150, 10) }, 150.0f, 80.0f);

            LOG_OUTPUT(L"RemoveAtEnd removes the last point.");
            points->RemoveAtEnd();
            verifyLayout({ wf::Point(30, 80), wf::Point(100, 0) }, 100.0f, 80.0f);
        });
    }

    void ValueCollectionsCoverageIntegrationTests::PointCollectionMarkupItemsMustBePoints()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        HRESULT doubleItemHr = S_OK;
        HRESULT pointItemsHr = E_FAIL;
        std::vector<wf::Point> pointItems;
        RunOnUIThread([&]()
        {
            auto load = [](const wchar_t* items)
            {
                return safe_cast<xaml_shapes::Polyline^>(xaml_markup::XamlReader::Load(
                    ref new Platform::String(L"<Polyline xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
                    L"<Polyline.Points><PointCollection>") + ref new Platform::String(items) + L"</PointCollection></Polyline.Points></Polyline>"));
            };

            LOG_OUTPUT(L"An x:Double item is not a point.");
            doubleItemHr = CaptureHResult([load]() { load(L"<x:Double>1</x:Double>"); });

            LOG_OUTPUT(L"Point items load in order.");
            pointItemsHr = CaptureHResult([&]()
            {
                pointItems = ReadAll<wf::Point>(load(L"<Point>10,20</Point><Point>-5,7</Point>")->Points);
            });
        });

        VERIFY_ARE_EQUAL(static_cast<HRESULT>(0x802B000A) /* E_XAMLPARSEFAILED */, doubleItemHr);
        VERIFY_ARE_EQUAL(S_OK, pointItemsHr);
        VerifySequence({ wf::Point(10, 20), wf::Point(-5, 7) }, pointItems, SamePoint);
    }

    void ValueCollectionsCoverageIntegrationTests::DoubleCollectionIteratorAndNullViewOut()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            auto values = ref new xaml_media::DoubleCollection();
            LOG_OUTPUT(L"An empty collection has no current item.");
            VERIFY_IS_TRUE(Iterate<double>(values).empty());

            values->Append(1.5);
            values->Append(-2.25);
            values->Append(4.0);
            const std::vector<double> expected = { 1.5, -2.25, 4.0 };
            VerifySequence(expected, Iterate<double>(values), std::equal_to<double>());

            auto view = values->GetView();
            VERIFY_IS_NOT_NULL(view);
            if (view != nullptr)
            {
                VerifySequence(expected, ReadAll<double>(view), std::equal_to<double>());
            }

            LOG_OUTPUT(L"GetView with a null out pointer fails and leaves the collection unchanged.");
            VERIFY_IS_TRUE(FAILED(GetViewWithNullOut<double>(values)));
            VerifySequence(expected, Iterate<double>(values), std::equal_to<double>());
        });
    }

    void ValueCollectionsCoverageIntegrationTests::TextHighlighterRangesIndexOfAndIteration()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            auto ranges = (ref new xaml_docs::TextHighlighter())->Ranges;
            ranges->Append(MakeRange(0, 3));
            ranges->Append(MakeRange(5, 2));
            VerifySequence({ MakeRange(0, 3), MakeRange(5, 2) }, Iterate<xaml_docs::TextRange>(ranges), SameRange);

            LOG_OUTPUT(L"IndexOf matches both the start index and the length.");
            unsigned int index = 99;
            VERIFY_IS_TRUE(ranges->IndexOf(MakeRange(5, 2), &index));
            VERIFY_ARE_EQUAL(1u, index);
            VERIFY_IS_TRUE(ranges->IndexOf(MakeRange(0, 3), &index));
            VERIFY_ARE_EQUAL(0u, index);
            VERIFY_IS_FALSE(ranges->IndexOf(MakeRange(5, 3), &index));
            VERIFY_IS_FALSE(ranges->IndexOf(MakeRange(2, 5), &index));
            VERIFY_IS_FALSE(ranges->IndexOf(MakeRange(1, 1), &index));
            VERIFY_ARE_EQUAL(2u, ranges->Size);
        });
    }

    void ValueCollectionsCoverageIntegrationTests::ZoomSnapPointsValueTypeCollectionContract()
    {
        TestCleanupWrapper cleanup;
        LoadEmptyContent();

        RunOnUIThread([]()
        {
            DisableErrorReportingScopeGuard errorGuard;
            auto points = (ref new xaml_controls::ScrollViewer())->ZoomSnapPoints;
            auto observable = safe_cast<wfc::IObservableVector<float>^>(points);
            auto first = std::make_shared<ChangeList>();
            auto second = std::make_shared<ChangeList>();
            auto firstToken = observable->VectorChanged += MakeChangeRecorder(first);
            auto secondToken = observable->VectorChanged += MakeChangeRecorder(second);
            auto verifyBoth = [first, second](std::initializer_list<Change> expected)
            {
                VerifyChanges(first, expected);
                VerifyChanges(second, expected);
            };
            auto verifyContents = [points](const std::vector<float>& expected)
            {
                VerifySequence(expected, ReadAll<float>(points), std::equal_to<float>());
            };

            points->Append(1.0f);
            points->Append(2.0f);
            verifyBoth({ { wfc::CollectionChange::ItemInserted, 0u }, { wfc::CollectionChange::ItemInserted, 1u } });
            points->InsertAt(0, 0.5f);
            verifyBoth({ { wfc::CollectionChange::ItemInserted, 0u } });
            verifyContents({ 0.5f, 1.0f, 2.0f });

            unsigned int index = 99;
            VERIFY_IS_TRUE(points->IndexOf(2.0f, &index));
            VERIFY_ARE_EQUAL(2u, index);
            VERIFY_IS_TRUE(points->IndexOf(0.5f, &index));
            VERIFY_ARE_EQUAL(0u, index);
            VERIFY_IS_FALSE(points->IndexOf(7.0f, &index));

            LOG_OUTPUT(L"GetView returns the same values; a null out pointer fails.");
            auto view = points->GetView();
            VERIFY_IS_NOT_NULL(view);
            if (view != nullptr)
            {
                VerifySequence({ 0.5f, 1.0f, 2.0f }, ReadAll<float>(view), std::equal_to<float>());
                VERIFY_IS_TRUE(view->IndexOf(1.0f, &index));
                VERIFY_ARE_EQUAL(1u, index);
            }
            VERIFY_IS_TRUE(FAILED(GetViewWithNullOut<float>(points)));

            LOG_OUTPUT(L"Out-of-range reads and writes fail without changes or notifications.");
            VERIFY_IS_TRUE(FAILED(CaptureHResult([points]() { points->GetAt(3); })));
            VERIFY_IS_TRUE(FAILED(CaptureHResult([points]() { points->SetAt(3, 9.0f); })));
            verifyBoth({});
            verifyContents({ 0.5f, 1.0f, 2.0f });

            points->SetAt(1, 1.25f);
            verifyBoth({ { wfc::CollectionChange::ItemChanged, 1u } });
            points->RemoveAtEnd();
            verifyBoth({ { wfc::CollectionChange::ItemRemoved, 2u } });
            verifyContents({ 0.5f, 1.25f });

            VerifyIids(points, {
                __uuidof(wfc::IVector<float>^), __uuidof(wfc::IObservableVector<float>^),
                __uuidof(wfc::IVectorView<float>^), __uuidof(wfc::IIterable<float>^) });
            auto iterator = points->First();
            VerifyIids(iterator, { __uuidof(wfc::IIterator<float>^) });
            VERIFY_IS_TRUE(iterator->HasCurrent);
            VERIFY_ARE_EQUAL(0.5f, iterator->Current);

            LOG_OUTPUT(L"A removed handler is no longer called; removing it again leaves the other handler registered.");
            observable->VectorChanged -= firstToken;
            CaptureHResult([observable, firstToken]() { observable->VectorChanged -= firstToken; });
            points->Append(3.0f);
            VerifyChanges(first, {});
            VerifyChanges(second, { { wfc::CollectionChange::ItemInserted, 2u } });

            points->Clear();
            VERIFY_ARE_EQUAL(0u, points->Size);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(second->size()));
            if (second->size() == 1)
            {
                VERIFY_ARE_EQUAL(static_cast<int>(wfc::CollectionChange::Reset), static_cast<int>(second->front().first));
            }
            second->clear();

            LOG_OUTPUT(L"RemoveAtEnd on an empty collection fails without a notification.");
            VERIFY_IS_TRUE(FAILED(CaptureHResult([points]() { points->RemoveAtEnd(); })));
            VERIFY_ARE_EQUAL(0u, points->Size);
            VerifyChanges(second, {});
            observable->VectorChanged -= secondToken;
            VerifyChanges(first, {});
        });
    }

    void ValueCollectionsCoverageIntegrationTests::SelectedDatesChangedArgsIndexOfDates()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::CalendarView^ calendar = nullptr;
        const auto date = MakeDate(2010, 1, 15);
        const auto otherDate = MakeDate(2010, 1, 16);

        LoadContent([&]()
        {
            calendar = ref new xaml_controls::CalendarView();
            calendar->MinDate = MakeDate(2010, 1, 1);
            calendar->MaxDate = MakeDate(2010, 1, 31);
            calendar->SelectionMode = xaml_controls::CalendarViewSelectionMode::Multiple;
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(calendar);
            return root;
        });

        RunOnUIThread([&]()
        {
            struct Lookup { unsigned int size = 0; bool date = false; unsigned int dateIndex = 99; bool other = true; };
            struct Record { Lookup added; Lookup removed; };
            auto records = std::make_shared<std::vector<Record>>();
            auto lookUp = [date, otherDate](wfc::IVectorView<wf::DateTime>^ dates)
            {
                Lookup result;
                unsigned int otherIndex = 99;
                result.size = dates->Size;
                result.date = dates->IndexOf(date, &result.dateIndex);
                result.other = dates->IndexOf(otherDate, &otherIndex);
                return result;
            };
            auto token = calendar->SelectedDatesChanged += ref new wf::TypedEventHandler<xaml_controls::CalendarView^, xaml_controls::CalendarViewSelectedDatesChangedEventArgs^>(
                [records, lookUp](xaml_controls::CalendarView^, xaml_controls::CalendarViewSelectedDatesChangedEventArgs^ e)
            {
                records->push_back({ lookUp(e->AddedDates), lookUp(e->RemovedDates) });
            });

            calendar->SelectedDates->Append(date);
            calendar->SelectedDates->RemoveAt(0);
            calendar->SelectedDatesChanged -= token;
            calendar = nullptr;

            VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(records->size()));
            if (records->size() != 2)
            {
                return;
            }
            LOG_OUTPUT(L"Selecting: AddedDates holds the date only.");
            const auto& selected = (*records)[0];
            VERIFY_ARE_EQUAL(1u, selected.added.size);
            VERIFY_IS_TRUE(selected.added.date);
            VERIFY_ARE_EQUAL(0u, selected.added.dateIndex);
            VERIFY_IS_FALSE(selected.added.other);
            VERIFY_ARE_EQUAL(0u, selected.removed.size);
            VERIFY_IS_FALSE(selected.removed.date);

            LOG_OUTPUT(L"Deselecting: RemovedDates holds the date only.");
            const auto& deselected = (*records)[1];
            VERIFY_ARE_EQUAL(0u, deselected.added.size);
            VERIFY_IS_FALSE(deselected.added.date);
            VERIFY_ARE_EQUAL(1u, deselected.removed.size);
            VERIFY_IS_TRUE(deselected.removed.date);
            VERIFY_ARE_EQUAL(0u, deselected.removed.dateIndex);
            VERIFY_IS_FALSE(deselected.removed.other);
        });
    }

    void ValueCollectionsCoverageIntegrationTests::TextBoxValidationErrorsIsObservable()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::TextBox^ textBox = nullptr;
        LoadContent([&]()
        {
            textBox = ref new xaml_controls::TextBox();
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(textBox);
            return root;
        });

        RunOnUIThread([&]()
        {
            // Read only: adding validation errors to a real TextBox terminates the test host.
            auto control = safe_cast<xaml_controls::IInputValidationControl^>(textBox);
            textBox = nullptr;
            auto errors = control->ValidationErrors;
            VERIFY_IS_NOT_NULL(errors);
            if (errors == nullptr)
            {
                return;
            }
            VERIFY_ARE_EQUAL(0u, errors->Size);
            VERIFY_IS_FALSE(control->HasValidationErrors);
            VERIFY_IS_TRUE(IsSameObject(errors, control->ValidationErrors));
            VerifyIids(errors, {
                __uuidof(wfc::IObservableVector<xaml_controls::InputValidationError^>^),
                __uuidof(wfc::IVector<xaml_controls::InputValidationError^>^) });
        });
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Collections
