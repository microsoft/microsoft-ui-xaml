// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Framework { namespace Layout {

    class PanelIntegrationTests : public WEX::TestClass<PanelIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(PanelIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
            TEST_METHOD_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(VerifyChildrenTransitionsSetOnPopulatedPanelAnimateExistingChildren)
            TEST_METHOD_PROPERTY(L"Description", L"Setting Panel.ChildrenTransitions on a panel that already has children makes those children play a reposition transition when they later move; a panel without transitions does not animate.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VerifyPrintPreviewDrawsPanelBackgroundAndBorder)
            TEST_METHOD_PROPERTY(L"Description", L"A print preview page of a panel with a background and a border brush shows the border and background at the panel's position on a white page.")
            TEST_METHOD_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_METHOD()
    };

} } } } } } // Microsoft::UI::Xaml::Tests::Framework::Layout
