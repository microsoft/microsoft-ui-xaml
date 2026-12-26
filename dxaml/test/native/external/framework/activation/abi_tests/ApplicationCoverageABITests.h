// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <wex.common.h>
#include <wextestclass.h>
#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Activation {

    // ABI-level tests for the Application object of the WPF test host (a default, non-derived Application).
    class ApplicationCoverageABITests
    {
    public:
        BEGIN_TEST_CLASS(ApplicationCoverageABITests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)

        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ApplicationInspectableSurfaceAnswersEveryReportedInterface)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that Application.Current reports its runtime class name, that every interface it reports from GetIids can be queried and has the object's identity, that the public Application runtime class interfaces are reported, that the overridable and UWP-support interfaces are answered with the same identity, and that an unrelated interface is refused.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ApplicationOverridesValidateArgsAndDefaultsSucceed)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that the default Application.OnWindowCreated and Application.OnBackgroundActivated reject null args with E_INVALIDARG and succeed for valid args without keeping them, leaving Application.Current unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(PrivateApplicationSurfaceIslandRootSyncWindowAndShutdownModel)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies the private Application surface: CreateIslandRoot validates its out pointer and creates distinct islands that RemoveIsland accepts, SetSynchronizationWindow is not implemented, and ShutdownModel is Version2 by default and accepts only Version1 and Version2.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(UwpSupportPropertiesAndPlmRemovalOnUIThread)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that RequiresPointerMode validates its out pointer and reports the default Auto, stably, and that removing a Suspending registration that was never made succeeds on the UI thread.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ApplicationThreadAffinityFromNonUIThread)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that Application.Current is the same object on a thread without XAML, that the UI thread's OnExplicitShutdown DispatcherShutdownMode can't be read or written there (RPC_E_WRONG_THREAD), and that the UI thread's value is unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SecondApplicationActivationIsRejected)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that activating or creating a second Application while one exists fails with E_UNEXPECTED, returns no instance, and leaves Application.Current and its DebugSettings unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(EnableFailFastOnStowedExceptionTogglesDebugSetting)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that the private Application statics EnableFailFastOnStowedException succeeds and turns DebugSettings.FailFastOnErrors on, and that turning it back off is observed.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(ApplicationApiCallsEmitPublicApiCallEvents)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that Application API calls emit PublicApiCall telemetry while the Xaml provider is enabled: CreateIslandRoot and EnableFailFastOnStowedException with HR 0, and OnWindowCreated, OnBackgroundActivated (null args) and SetSynchronizationWindow with a stop event carrying the failing HRESULT each call returns.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(SuspendingAndBackgroundHandlersRegisterOffTheUIThread)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that on a thread without Xaml, Application.Suspending, Resuming, LeavingBackground and EnteredBackground accept a handler with a non-zero token (distinct tokens for two Suspending handlers) and that each registration can be removed with its token.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(RequestedThemeIsNotSettableAfterAppXamlLoaded)
            TEST_METHOD_PROPERTY(L"Description", L"Verifies that once Xaml has started and loaded the app's App.xaml, setting Application.RequestedTheme fails with E_NOT_SUPPORTED and leaves the theme unchanged.")
        END_TEST_METHOD()
    };
} } } } } }
