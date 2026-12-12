// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Printing {

class PrintDocumentLifetimeTests : public WEX::TestClass<PrintDocumentLifetimeTests>
{
public:
    BEGIN_TEST_CLASS(PrintDocumentLifetimeTests)
        TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
        TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
        TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        TEST_CLASS_PROPERTY(L"__ExecutionUnit", L"1d91ef47-c885-45e2-a578-7aaf1a1b1296;df11dd90-2e1d-45ff-93cb-cd6c0b87e24d")
    END_TEST_CLASS()

    TEST_CLASS_SETUP(ClassSetup)
    TEST_METHOD_CLEANUP(TestCleanup)

    BEGIN_TEST_METHOD(MakeDocumentAfterOwnerReleaseDoesNotCrash)
        TEST_METHOD_PROPERTY(L"Description", L"Validates that retained PrintDocumentSource callbacks handle live and expired owners without crashing.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD();

    BEGIN_TEST_METHOD(MakeDocumentRaisesAddPagesWithThePrintTaskOptions)
        TEST_METHOD_PROPERTY(L"Description", L"When the print system calls MakeDocument on a live PrintDocument's document source from a worker thread with print task options and a package target, the PrintDocument raises AddPages exactly once on the UI thread, and its args carry the print task options that were passed in.")
        TEST_METHOD_PROPERTY(L"TestPass:IncludeOnlyOn", L"Desktop")
    END_TEST_METHOD();
};

} } } } } }
