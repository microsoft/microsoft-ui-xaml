// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace ErrorReporting {

    // Named for the product path these scenarios take (errors that reach the XAML error service). The tests verify only
    // the observable outcome: an unhandled image failure is not fatal, and a rejected dictionary entry fails with a
    // specific HRESULT.
    class ErrorServiceFallbackIntegrationTests : public WEX::TestClass<ErrorServiceFallbackIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(ErrorServiceFallbackIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(UnhandledBitmapImageFailureIsRecoverable)
            TEST_METHOD_PROPERTY(L"Description",
                L"A BitmapImage without ImageFailed handlers fails to load twice; the unhandled failure is not fatal: the visual tree "
                L"stays intact, the Image reports each failure once, and the same BitmapImage later opens a valid image.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UnhandledImageElementFailureKeepsTreeAndLaterLoadSucceeds)
            TEST_METHOD_PROPERTY(L"Description",
                L"An Image with only an ImageOpened handler (no ImageFailed handler) fails to load twice; the unhandled failure is "
                L"not fatal: the visual tree stays intact and the same Image later raises ImageOpened.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SourcedResourceDictionaryRejectsLocalEntries)
            TEST_METHOD_PROPERTY(L"Description",
                L"A ResourceDictionary whose Source was loaded rejects local entries added from code and keeps its content, while "
                L"a dictionary without a Source accepts them and the sourced dictionary still accepts merged dictionaries.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(XamlObjectsExposeSupportErrorInfo)
            TEST_METHOD_PROPERTY(L"Description",
                L"A Grid, the UIElement.OpacityProperty dependency property and the Grid activation factory answer QueryInterface "
                L"for ISupportErrorInfo; InterfaceSupportsErrorInfo returns S_OK for an interface the owner implements; the "
                L"ISupportErrorInfo pointer answers ISupportErrorInfo again, resolves IUnknown and the owner's interface to the "
                L"owner's pointers and rejects an interface the owner lacks with E_NOINTERFACE; each owner stays usable afterwards.")
        END_TEST_METHOD()

    private:
        void RunUnhandledImageFailureScenario(bool imageHandlesFailure);
    };

} } } } } }
