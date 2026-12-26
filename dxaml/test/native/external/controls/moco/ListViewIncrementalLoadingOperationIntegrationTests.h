// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace MoCo {

    class ListViewIncrementalLoadingOperationIntegrationTests : public WEX::TestClass<ListViewIncrementalLoadingOperationIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ListViewIncrementalLoadingOperationIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ExplicitLoadOperationForwardsCancelAndCloseToDataSource)
            TEST_METHOD_PROPERTY(L"Description", L"The operation from ListView.LoadMoreItemsAsync honors the IAsyncInfo state rules (write-once Completed, Close only when terminal, Status after Close fails) and forwards Cancel and Close to the data source operation exactly once.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EdgeLoadRetriesAfterDataSourceReportsCanceledOrError)
            TEST_METHOD_PROPERTY(L"Description", L"With IncrementalLoadingTrigger=Edge, a data source load that ends Canceled or with an Error lets the list request again, and no request follows once HasMoreItems is false.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EdgeLoadRetriesAfterStrictDataSourceReportsCanceledOrError)
            TEST_METHOD_PROPERTY(L"Description", L"The list also requests again when GetResults of the canceled or failed data source load fails, as the IAsyncOperation contract says.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EdgeLoadWaitsForScrollAfterThreeFailedLoads)
            TEST_METHOD_PROPERTY(L"Description", L"After three failed loads in a row the list doesn't request again by itself. The next scroll near the end does it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EdgeLoadRequestsFromNewItemsSourceAfterFailedLoads)
            TEST_METHOD_PROPERTY(L"Description", L"The failed loads of a data source don't count for the next ItemsSource.")
        END_TEST_METHOD()
    };

} } } } } }