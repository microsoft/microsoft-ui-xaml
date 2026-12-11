// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Foundation { namespace Graphics { namespace BackgroundTaskStatics {

        class RenderingBackgroundTaskStaticsTests : public WEX::TestClass<RenderingBackgroundTaskStaticsTests>
        {
        public:
            BEGIN_TEST_CLASS(RenderingBackgroundTaskStaticsTests)
                TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
                TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
                TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            END_TEST_CLASS()

            TEST_CLASS_SETUP(ClassSetup)
            TEST_METHOD_SETUP(TestSetup)
            TEST_METHOD_CLEANUP(TestCleanup)

            BEGIN_TEST_METHOD(ResourcesReturnsApplicationResourcesOnlyOnUIThread)
                TEST_METHOD_PROPERTY(L"Description", L"The private XamlRenderingBackgroundTask.Resources static returns the current Application.Resources dictionary on the UI thread (following a replacement) and fails with RPC_E_WRONG_THREAD on a thread without XAML.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SetScalePercentageRequiresUIThreadAndLeavesIslandScale)
                TEST_METHOD_PROPERTY(L"Description", L"The private XamlRenderingBackgroundTask.SetScalePercentage static fails with RPC_E_WRONG_THREAD on a thread without XAML; on the UI thread, without a test scale override, it accepts 0 and 150 percent (200 if the island is already at 1.5) without changing the island's rasterization scale, raising XamlRoot.Changed or changing the rendered pixel size of island content.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(SetScalePercentageScalesCoreWindowRootImageNaturalSize)
                TEST_METHOD_PROPERTY(L"Description", L"Without a test scale override, the private XamlRenderingBackgroundTask.SetScalePercentage static sets the scale of the CoreWindow content root, which LoadedImageSurface.NaturalSize divides the image's pixel size by: 0 percent leaves it unchanged, 150 percent gives two thirds of the pixel size and 100 percent restores it.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(DerivedTaskBaseOnRunValidatesInstanceAndDoesNothing)
                TEST_METHOD_PROPERTY(L"Description", L"A derived XamlRenderingBackgroundTask that calls the base OnRun gets E_INVALIDARG for a null instance; with an instance the base implementation returns without touching it and without re-entering the override.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(TracedStaticsAndBaseOnRunReportTheirResults)
                TEST_METHOD_PROPERTY(L"Description", L"While the Microsoft-Windows-XAML ETW provider is enabled, the private XamlRenderingBackgroundTask statics SetScalePercentage (off the UI thread, RPC_E_WRONG_THREAD) and EnableStandaloneHosting (S_OK) and the base OnRun of a derived task (null instance, E_INVALIDARG) each write a PublicApiCall stop event with the result they return.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()

            BEGIN_TEST_METHOD(ComposedTaskInnerReportsRuntimeClassAndInterfaces)
                TEST_METHOD_PROPERTY(L"Description", L"The inner object that XamlRenderingBackgroundTask's factory composes with an app outer reports its runtime class name and lists its public interfaces, each of which it answers through QueryInterface.")
                TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
            END_TEST_METHOD()
        };

    } } }
} } } }
