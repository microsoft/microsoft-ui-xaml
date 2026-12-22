// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <DocumentSource.h>
#include <thread>
#include <memory>
#include "PrintDocumentLifetimeTests.h"
#include "PrintPreviewTestHarness.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TestEvent.h>

using namespace Platform;
using namespace Microsoft::UI::Xaml::Printing;
using namespace test_infra;
using namespace Microsoft::UI::Xaml::Tests::Common;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

bool PrintDocumentLifetimeTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool PrintDocumentLifetimeTests::TestCleanup()
{
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void PrintDocumentLifetimeTests::MakeDocumentAfterOwnerReleaseDoesNotCrash()
{
    TestCleanupWrapper cleanup;
    Microsoft::WRL::ComPtr<IPrintDocumentPageSource> documentSource;
    Microsoft::WRL::ComPtr<IPrintPreviewPageCollection> previewPageCollection;
    Platform::WeakReference printDocumentWeakReference;

    struct CallResults
    {
        HRESULT initializeResult = E_FAIL;
        HRESULT makeDocumentResult = E_FAIL;
        HRESULT getPreviewCollectionResult = E_FAIL;
        HRESULT paginateResult = E_FAIL;
        HRESULT makePageResult = E_FAIL;
        bool previewCollectionReturned = false;
    };

    auto callPrintMethods = [&]()
    {
        CallResults results;
        std::thread worker([&]()
        {
            results.initializeResult = ::RoInitialize(RO_INIT_MULTITHREADED);
            if (SUCCEEDED(results.initializeResult))
            {
                results.makeDocumentResult = documentSource->MakeDocument(nullptr, nullptr);

                Microsoft::WRL::ComPtr<IPrintPreviewPageCollection> returnedPreviewCollection;
                results.getPreviewCollectionResult = documentSource->GetPreviewPageCollection(nullptr, &returnedPreviewCollection);
                results.previewCollectionReturned = returnedPreviewCollection != nullptr;
                if (returnedPreviewCollection)
                {
                    previewPageCollection = returnedPreviewCollection;
                }
                if (previewPageCollection)
                {
                    results.paginateResult = previewPageCollection->Paginate(0, nullptr);
                    results.makePageResult = previewPageCollection->MakePage(1, 100.0f, 100.0f);
                }

                ::RoUninitialize();
            }
        });
        worker.join();
        return results;
    };

    CallResults liveOwnerResults;
    RunOnUIThread([&]()
    {
        PrintDocument^ printDocument = ref new PrintDocument();
        Object^ managedDocumentSource = printDocument->DocumentSource;
        auto documentSourceInspectable = reinterpret_cast<IInspectable*>(managedDocumentSource);

        VERIFY_SUCCEEDED(documentSourceInspectable->QueryInterface(IID_PPV_ARGS(&documentSource)));
        printDocumentWeakReference = Platform::WeakReference(printDocument);

        liveOwnerResults = callPrintMethods();
        printDocument = nullptr;
        VERIFY_IS_NULL(printDocumentWeakReference.Resolve<PrintDocument>());
    });

    VERIFY_SUCCEEDED(liveOwnerResults.initializeResult);
    VERIFY_ARE_EQUAL(S_OK, liveOwnerResults.makeDocumentResult);
    VERIFY_ARE_EQUAL(S_OK, liveOwnerResults.getPreviewCollectionResult);
    VERIFY_ARE_EQUAL(S_OK, liveOwnerResults.paginateResult);
    VERIFY_ARE_EQUAL(S_OK, liveOwnerResults.makePageResult);
    VERIFY_IS_TRUE(liveOwnerResults.previewCollectionReturned);
    VERIFY_IS_NOT_NULL(previewPageCollection.Get());
    TestServices::WindowHelper->WaitForIdle();

    const auto expiredOwnerResults = callPrintMethods();
    VERIFY_SUCCEEDED(expiredOwnerResults.initializeResult);
    VERIFY_ARE_EQUAL(E_UNEXPECTED, expiredOwnerResults.makeDocumentResult);
    VERIFY_ARE_EQUAL(E_UNEXPECTED, expiredOwnerResults.getPreviewCollectionResult);
    VERIFY_ARE_EQUAL(E_UNEXPECTED, expiredOwnerResults.paginateResult);
    VERIFY_ARE_EQUAL(E_UNEXPECTED, expiredOwnerResults.makePageResult);
    VERIFY_IS_FALSE(expiredOwnerResults.previewCollectionReturned);
}

void PrintDocumentLifetimeTests::MakeDocumentRaisesAddPagesWithThePrintTaskOptions()
{
    TestCleanupWrapper cleanup;
    using namespace PrintPreview;

    // The print system's settings and package target. The target has no final-print package (only the preview one), so the
    // print control the final print would write to is never created; the document still enters the print stage and asks
    // the app for its pages.
    auto capture = std::make_shared<PreviewCapture>();
    Microsoft::WRL::ComPtr<PrintTaskOptionsDouble> options = Microsoft::WRL::Make<PrintTaskOptionsDouble>(200.0f, 100.0f, capture);
    Microsoft::WRL::ComPtr<IPrintPreviewDxgiPackageTarget> previewTarget = Microsoft::WRL::Make<PreviewDxgiTarget>(capture);
    Microsoft::WRL::ComPtr<IPrintDocumentPackageTarget> packageTarget = Microsoft::WRL::Make<PreviewPackageTarget>(previewTarget);
    Microsoft::WRL::ComPtr<IUnknown> optionsIdentity;
    VERIFY_SUCCEEDED(options.As(&optionsIdentity));

    struct AddPagesRecord
    {
        int count = 0;
        HRESULT readResult = E_PENDING;
        bool argsCarryTheOptions = false;
        HRESULT completeResult = E_PENDING;
    };
    auto record = std::make_shared<AddPagesRecord>();
    auto raised = std::make_shared<Event>();

    PrintDocument^ printDocument = nullptr;
    ::Windows::Foundation::EventRegistrationToken addPagesToken = {};
    Microsoft::WRL::ComPtr<IPrintDocumentPageSource> documentSource;
    auto release = wil::scope_exit([&]()
    {
        try
        {
            RunOnUIThread([&]()
            {
                try
                {
                    if (printDocument)
                    {
                        printDocument->AddPages -= addPagesToken;
                    }
                }
                catch (...)
                {
                }
                documentSource = nullptr;
                printDocument = nullptr;
            });
        }
        catch (...)
        {
        }
    });

    RunOnUIThread([&]()
    {
        printDocument = ref new PrintDocument();
        IUnknown* expectedIdentity = optionsIdentity.Get();
        addPagesToken = printDocument->AddPages += ref new AddPagesEventHandler(
            [record, raised, expectedIdentity](Object^ sender, AddPagesEventArgs^ args)
            {
                ++record->count;
                try
                {
                    Object^ taskOptions = args->PrintTaskOptions;
                    record->readResult = S_OK;
                    Microsoft::WRL::ComPtr<IUnknown> identity;
                    if (taskOptions != nullptr &&
                        SUCCEEDED(reinterpret_cast<IInspectable*>(taskOptions)->QueryInterface(IID_PPV_ARGS(&identity))))
                    {
                        record->argsCarryTheOptions = identity.Get() == expectedIdentity;
                    }
                }
                catch (Platform::Exception^ e)
                {
                    record->readResult = e->HResult;
                }

                try
                {
                    safe_cast<PrintDocument^>(sender)->AddPagesComplete();
                    record->completeResult = S_OK;
                }
                catch (Platform::Exception^ e)
                {
                    record->completeResult = e->HResult;
                }
                raised->Set();
            });

        Object^ managedDocumentSource = printDocument->DocumentSource;
        VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(managedDocumentSource)->QueryInterface(IID_PPV_ARGS(&documentSource)));
    });
    VERIFY_IS_NOT_NULL(documentSource.Get());

    // The print system calls MakeDocument from one of its own (MTA) threads.
    HRESULT initializeResult = E_PENDING;
    HRESULT makeDocumentResult = E_PENDING;
    std::thread printSystem([&initializeResult, &makeDocumentResult, documentSource, options, packageTarget]()
    {
        initializeResult = ::RoInitialize(RO_INIT_MULTITHREADED);
        if (SUCCEEDED(initializeResult))
        {
            makeDocumentResult = documentSource->MakeDocument(static_cast<IInspectable*>(options.Get()), packageTarget.Get());
            ::RoUninitialize();
        }
    });
    printSystem.join();
    VERIFY_SUCCEEDED(initializeResult);
    VERIFY_ARE_EQUAL(S_OK, makeDocumentResult);

    const bool addPagesRaised = raised->WaitForNoThrow(std::chrono::seconds(30));
    TestServices::WindowHelper->WaitForIdle();

    int count = 0;
    HRESULT readResult = E_PENDING;
    bool argsCarryTheOptions = false;
    HRESULT completeResult = E_PENDING;
    RunOnUIThread([&]()
    {
        count = record->count;
        readResult = record->readResult;
        argsCarryTheOptions = record->argsCarryTheOptions;
        completeResult = record->completeResult;
    });
    LOG_OUTPUT(L"AddPages raised %d time(s); reading the options 0x%08X; same options %d; AddPagesComplete 0x%08X.",
        count, static_cast<unsigned int>(readResult), argsCarryTheOptions ? 1 : 0, static_cast<unsigned int>(completeResult));

    VERIFY_IS_TRUE(addPagesRaised, L"AddPages is raised after MakeDocument");
    VERIFY_ARE_EQUAL(1, count);
    VERIFY_ARE_EQUAL(S_OK, readResult);
    VERIFY_IS_TRUE(argsCarryTheOptions, L"The AddPages args carry the print task options passed to MakeDocument");
    VERIFY_ARE_EQUAL(S_OK, completeResult);
}

} } } } } }
