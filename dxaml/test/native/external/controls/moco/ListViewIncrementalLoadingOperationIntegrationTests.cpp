// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ListViewIncrementalLoadingOperationIntegrationTests.h"

#include <collection.h>
#include <CommonTestSetupHelper.h>
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ScrollingCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Controls::ScrollingCoverageTestHelpers;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MoCo {

    typedef wf::IAsyncOperation<xaml_data::LoadMoreItemsResult> LoadOperation;
    typedef wf::AsyncOperationCompletedHandler<xaml_data::LoadMoreItemsResult> LoadCompletedHandler;

    // A data source load operation that records the Cancel ('X') and Close ('C') calls it receives; the test completes
    // it with Finish. With strict, GetResults fails unless the load completed, per the IAsyncOperation contract. Without
    // it, GetResults returns its (zero) count in any state. With reportCancel, Cancel reports Canceled to the stored
    // handler and then releases the handler, as a typical source does.
    ref class RecordingLoadOperation sealed : public LoadOperation
    {
    internal:
        RecordingLoadOperation(bool reportCancel, bool strict)
            : m_reportCancel(reportCancel), m_strict(strict), m_status(wf::AsyncStatus::Started)
        {
        }

        std::wstring Calls() { return m_calls; }

        void Finish(wf::AsyncStatus status)
        {
            m_status = status;
            auto completed = m_completed;
            m_completed = nullptr;
            if (completed)
            {
                try { completed(this, status); } catch (Platform::Exception^) {}
            }
        }

    public:
        virtual property LoadCompletedHandler^ Completed
        {
            LoadCompletedHandler^ get() { return m_completed; }
            void set(LoadCompletedHandler^ value) { m_completed = value; }
        }

        virtual xaml_data::LoadMoreItemsResult GetResults()
        {
            if (m_strict && m_status != wf::AsyncStatus::Completed)
            {
                throw ref new Platform::COMException(E_ILLEGAL_METHOD_CALL);
            }

            xaml_data::LoadMoreItemsResult result = {};
            return result;
        }

        virtual property unsigned int Id { unsigned int get() { return 1; } }
        virtual property wf::AsyncStatus Status { wf::AsyncStatus get() { return m_status; } }

        virtual property wf::HResult ErrorCode
        {
            wf::HResult get()
            {
                wf::HResult result;
                result.Value = (m_status == wf::AsyncStatus::Error) ? E_FAIL : S_OK;
                return result;
            }
        }

        virtual void Cancel()
        {
            m_calls += L'X';
            if (m_reportCancel && m_status == wf::AsyncStatus::Started)
            {
                Finish(wf::AsyncStatus::Canceled);
            }
        }

        // Keeps the handler on Close; see the note on ExplicitLoadOperationForwardsCancelAndCloseToDataSource.
        virtual void Close() { m_calls += L'C'; }

    private:
        bool m_reportCancel;
        bool m_strict;
        wf::AsyncStatus m_status;
        std::wstring m_calls;
        LoadCompletedHandler^ m_completed;
    };

    // A source that starts with three items, supports incremental loading and keeps every load operation it hands out.
    ref class RecordingIncrementalSource sealed : public wfc::IIterable<Platform::Object^>, public xaml_data::ISupportIncrementalLoading
    {
    internal:
        RecordingIncrementalSource()
            : m_items(ref new Platform::Collections::Vector<Platform::Object^>()), m_reportCancel(false), m_strict(false), m_hasMoreItems(true)
        {
            AddItems(3);
        }

        void AddItems(int count)
        {
            for (int i = 0; i < count; ++i)
            {
                m_items->Append(i);
            }
        }

        size_t RequestCount() { return m_requests.size(); }
        RecordingLoadOperation^ Request(size_t index) { return index < m_requests.size() ? m_requests[index] : nullptr; }
        void SetReportCancel(bool value) { m_reportCancel = value; }
        void SetStrict(bool value) { m_strict = value; }
        void SetHasMoreItems(bool value) { m_hasMoreItems = value; }

    public:
        virtual wfc::IIterator<Platform::Object^>^ First() { return m_items->First(); }
        virtual property bool HasMoreItems { bool get() { return m_hasMoreItems; } }

        virtual LoadOperation^ LoadMoreItemsAsync(unsigned int)
        {
            auto operation = ref new RecordingLoadOperation(m_reportCancel, m_strict);
            m_requests.push_back(operation);
            return operation;
        }

    private:
        Platform::Collections::Vector<Platform::Object^>^ m_items;
        std::vector<RecordingLoadOperation^> m_requests;
        bool m_reportCancel;
        bool m_strict;
        bool m_hasMoreItems;
    };

    namespace
    {
        xaml_controls::ListView^ LoadList(RecordingIncrementalSource^ source, const wchar_t* trigger)
        {
            xaml_controls::ListView^ list = nullptr;
            RunOnUIThread([&]()
            {
                list = safe_cast<xaml_controls::ListView^>(xaml_markup::XamlReader::Load(ref new Platform::String((std::wstring(
                    L"<ListView xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' Width='300' Height='300'"
                    L" DataFetchSize='1' IncrementalLoadingThreshold='1' IncrementalLoadingTrigger='") + trigger + L"'/>").c_str())));
                list->ItemsSource = source;
                TestServices::WindowHelper->WindowContent = list;
            });
            TestServices::WindowHelper->WaitForIdle();
            return list;
        }

        // Must run on the UI thread.
        template <typename TCall>
        HRESULT CaptureHr(const TCall& call)
        {
            try { call(); } catch (Platform::Exception^ e) { return e->HResult; }
            return S_OK;
        }

        // Completes the data source operation at index, waits for idle and returns the number of load requests.
        size_t FinishAndCount(RecordingIncrementalSource^ source, size_t index, wf::AsyncStatus status)
        {
            size_t count = 0;
            RunOnUIThread([&]()
            {
                auto operation = source->Request(index);
                if (operation)
                {
                    operation->Finish(status);
                }
            });
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]() { count = source->RequestCount(); });
            return count;
        }
    }

    bool ListViewIncrementalLoadingOperationIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ListViewIncrementalLoadingOperationIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    // Note: the operation returned by ListView.LoadMoreItemsAsync never completes and never invokes its Completed handler
    // (LoadMoreItemsOperation::RaisedCompleteWithResult only fires completion for automatic loads), so this test never
    // waits for it. Once fixed, the handler should run with Completed and GetResults().Count should equal the items the
    // data source loaded, and Cancel should invoke the handler with Canceled.
    // Also, a data source operation that releases the list's completion handler inside its own Close makes the handler's
    // destructor close the list's operation again; LoadMoreItemsOperation::OnClose then runs a second time before it has
    // dropped the data source operation and forwards a nested second Close. The data source here keeps the handler; once
    // fixed, a handler-releasing data source should also see exactly one Close.
    void ListViewIncrementalLoadingOperationIntegrationTests::ExplicitLoadOperationForwardsCancelAndCloseToDataSource()
    {
        TestCleanupWrapper cleanup;
        auto source = ref new RecordingIncrementalSource();
        auto list = LoadList(source, L"None");

        size_t requestsBefore = 99, requestsAfterFirst = 0, requestsAfterSecond = 0;
        auto statusStarted = wf::AsyncStatus::Error, statusAfterCancel = wf::AsyncStatus::Error;
        int handlerCalls = 0;
        unsigned int resultsCount = 99;
        HRESULT reassignHr = S_OK, resultsHr = S_OK, earlyCloseHr = S_OK, secondCloseHr = E_FAIL, statusAfterCloseHr = S_OK;
        HRESULT completedAfterCloseHr = S_OK, secondOpCloseHr = E_FAIL;
        std::wstring callsAfterEarlyClose, callsAfterCancel, callsAfterClose, callsAfterSecondClose, secondCallsAfterCancel, secondCallsAfterClose;
        RunOnUIThread([&]()
        {
            requestsBefore = source->RequestCount();
            auto op = list->LoadMoreItemsAsync();
            requestsAfterFirst = source->RequestCount();
            auto sourceOp = source->Request(0);
            if (!op || !sourceOp)
            {
                return;
            }
            statusStarted = op->Status;

            // Completed is write-once and reads back the assigned handler.
            auto calls = std::make_shared<int>(0);
            auto handler = ref new LoadCompletedHandler([calls](LoadOperation^, wf::AsyncStatus) { ++*calls; });
            op->Completed = handler;
            auto readBack = op->Completed;
            if (readBack)
            {
                readBack(op, wf::AsyncStatus::Completed);
            }
            handlerCalls = *calls;
            reassignHr = CaptureHr([&]() { op->Completed = handler; });

            // Nothing has been loaded through this operation yet.
            resultsHr = CaptureHr([&]() { resultsCount = op->GetResults().Count; });

            // Close is only legal in a terminal state, and a rejected Close must not reach the data source.
            earlyCloseHr = CaptureHr([&]() { op->Close(); });
            callsAfterEarlyClose = sourceOp->Calls();
            op->Cancel();
            statusAfterCancel = op->Status;
            callsAfterCancel = sourceOp->Calls();
            op->Close();
            callsAfterClose = sourceOp->Calls();
            secondCloseHr = CaptureHr([&]() { op->Close(); });
            callsAfterSecondClose = sourceOp->Calls();
            statusAfterCloseHr = CaptureHr([&]() { auto status = op->Status; (void)status; });
            completedAfterCloseHr = CaptureHr([&]() { auto completed = op->Completed; (void)completed; });

            // This time the data source reports Canceled to the list's handler (and drops it) when it is canceled. The
            // list must forward the app's Cancel and must have closed the data source operation exactly once by the time
            // the app closed its own operation; when that Close happens is not part of the contract.
            source->SetReportCancel(true);
            auto op2 = list->LoadMoreItemsAsync();
            requestsAfterSecond = source->RequestCount();
            auto sourceOp2 = source->Request(1);
            if (!op2 || !sourceOp2)
            {
                return;
            }
            op2->Cancel();
            secondCallsAfterCancel = sourceOp2->Calls();
            secondOpCloseHr = CaptureHr([&]() { op2->Close(); });
            secondCallsAfterClose = sourceOp2->Calls();
        });

        VERIFY_ARE_EQUAL(0u, static_cast<unsigned int>(requestsBefore));
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(requestsAfterFirst));
        VERIFY_ARE_EQUAL(wf::AsyncStatus::Started, statusStarted);
        VERIFY_ARE_EQUAL(1, handlerCalls);
        VERIFY_ARE_EQUAL(E_ILLEGAL_DELEGATE_ASSIGNMENT, reassignHr);
        LOG_OUTPUT(L"GetResults before any data arrived: hr 0x%08x, Count %u", resultsHr, resultsCount);
        VERIFY_IS_TRUE(resultsHr == E_ILLEGAL_METHOD_CALL || (resultsHr == S_OK && resultsCount == 0));
        VERIFY_ARE_EQUAL(E_ILLEGAL_STATE_CHANGE, earlyCloseHr);
        VERIFY_ARE_EQUAL(std::wstring(), callsAfterEarlyClose);
        VERIFY_ARE_EQUAL(wf::AsyncStatus::Canceled, statusAfterCancel);
        VERIFY_ARE_EQUAL(std::wstring(L"X"), callsAfterCancel);
        VERIFY_ARE_EQUAL(std::wstring(L"XC"), callsAfterClose);
        VERIFY_ARE_EQUAL(S_OK, secondCloseHr);
        VERIFY_ARE_EQUAL(std::wstring(L"XC"), callsAfterSecondClose);
        VERIFY_ARE_EQUAL(E_ILLEGAL_METHOD_CALL, statusAfterCloseHr);
        VERIFY_ARE_EQUAL(E_ILLEGAL_METHOD_CALL, completedAfterCloseHr);

        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(requestsAfterSecond));
        LOG_OUTPUT(L"Second source operation calls after Cancel: '%s'", secondCallsAfterCancel.c_str());
        VERIFY_IS_TRUE(!secondCallsAfterCancel.empty() && secondCallsAfterCancel[0] == L'X');
        VERIFY_ARE_EQUAL(S_OK, secondOpCloseHr);
        VERIFY_ARE_EQUAL(std::wstring(L"XC"), secondCallsAfterClose);
    }

    // The data source operations here are lenient: their GetResults also succeeds after Canceled/Error.
    // EdgeLoadRetriesAfterStrictDataSourceReportsCanceledOrError has the same request sequence for strict operations.
    void ListViewIncrementalLoadingOperationIntegrationTests::EdgeLoadRetriesAfterDataSourceReportsCanceledOrError()
    {
        TestCleanupWrapper cleanup;
        auto source = ref new RecordingIncrementalSource();
        LoadList(source, L"Edge");

        // Three items leave the list within the threshold, so it requests once and waits for that load.
        size_t initial = 0;
        RunOnUIThread([&]() { initial = source->RequestCount(); });
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(initial));
        if (initial != 1)
        {
            return;
        }
        const size_t afterCanceled = FinishAndCount(source, 0, wf::AsyncStatus::Canceled);
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(afterCanceled));
        if (afterCanceled != 2)
        {
            return;
        }
        const size_t afterError = FinishAndCount(source, 1, wf::AsyncStatus::Error);
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(afterError));
        if (afterError != 3)
        {
            return;
        }
        RunOnUIThread([&]() { source->SetHasMoreItems(false); });
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(FinishAndCount(source, 2, wf::AsyncStatus::Completed)));
    }

    void ListViewIncrementalLoadingOperationIntegrationTests::EdgeLoadRetriesAfterStrictDataSourceReportsCanceledOrError()
    {
        TestCleanupWrapper cleanup;
        auto source = ref new RecordingIncrementalSource();
        source->SetStrict(true);
        LoadList(source, L"Edge");

        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(FinishAndCount(source, 0, wf::AsyncStatus::Canceled)));
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(FinishAndCount(source, 1, wf::AsyncStatus::Error)));
        RunOnUIThread([&]() { source->SetHasMoreItems(false); });
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(FinishAndCount(source, 2, wf::AsyncStatus::Completed)));
    }

    void ListViewIncrementalLoadingOperationIntegrationTests::EdgeLoadWaitsForScrollAfterThreeFailedLoads()
    {
        TestCleanupWrapper cleanup;
        auto source = ref new RecordingIncrementalSource();
        source->AddItems(27);
        source->SetStrict(true);
        auto list = LoadList(source, L"Edge");
        xaml_controls::ScrollViewer^ scrollViewer = nullptr;
        RunOnUIThread([&]() { scrollViewer = TreeHelper::GetVisualChildByType<xaml_controls::ScrollViewer>(list); });
        VERIFY_IS_NOT_NULL(scrollViewer);
        if (!scrollViewer)
        {
            return;
        }

        // At its end the list requests again after the first and the second failure, but not after the third.
        double end = ReadView(scrollViewer).scrollableHeight;
        ChangeViewAndWait(scrollViewer, nullptr, end, nullptr, true /*disableAnimation*/);
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(FinishAndCount(source, 0, wf::AsyncStatus::Error)));
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(FinishAndCount(source, 1, wf::AsyncStatus::Error)));
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(FinishAndCount(source, 2, wf::AsyncStatus::Error)));

        // The next scroll near the end makes it request again.
        ChangeViewAndWait(scrollViewer, nullptr, end - 10.0, nullptr, true /*disableAnimation*/);
        RunOnUIThread([&]() { source->SetHasMoreItems(false); });
        VERIFY_ARE_EQUAL(4u, static_cast<unsigned int>(FinishAndCount(source, 3, wf::AsyncStatus::Completed)));
    }

    void ListViewIncrementalLoadingOperationIntegrationTests::EdgeLoadRequestsFromNewItemsSourceAfterFailedLoads()
    {
        TestCleanupWrapper cleanup;
        auto oldSource = ref new RecordingIncrementalSource();
        oldSource->SetStrict(true);
        auto list = LoadList(oldSource, L"Edge");
        VERIFY_ARE_EQUAL(2u, static_cast<unsigned int>(FinishAndCount(oldSource, 0, wf::AsyncStatus::Error)));
        VERIFY_ARE_EQUAL(3u, static_cast<unsigned int>(FinishAndCount(oldSource, 1, wf::AsyncStatus::Error)));

        // The third load fails too, but by then the list shows another source.
        auto newSource = ref new RecordingIncrementalSource();
        RunOnUIThread([&]() { list->ItemsSource = newSource; });
        TestServices::WindowHelper->WaitForIdle();
        FinishAndCount(oldSource, 2, wf::AsyncStatus::Error);

        RunOnUIThread([&]() { newSource->SetHasMoreItems(false); });
        VERIFY_ARE_EQUAL(1u, static_cast<unsigned int>(FinishAndCount(newSource, 0, wf::AsyncStatus::Completed)));
    }

} } } } } }