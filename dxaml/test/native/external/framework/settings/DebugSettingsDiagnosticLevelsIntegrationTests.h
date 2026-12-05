// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace Settings {

    class DebugSettingsDiagnosticLevelsIntegrationTests : public WEX::TestClass<DebugSettingsDiagnosticLevelsIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(DebugSettingsDiagnosticLevelsIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(TextPerformanceVisualizationGetterTracksSetterOnUIThreadOnly)
            TEST_METHOD_PROPERTY(L"Description",
                L"DebugSettings.IsTextPerformanceVisualizationEnabled reads back false by default and every value set on the UI thread; "
                L"reads and writes from a thread without XAML fail with RPC_E_WRONG_THREAD and leave the value unchanged.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(LayoutCycleDebugBreakLevelRoundTripsIndependentOfTracingLevel)
            TEST_METHOD_PROPERTY(L"Description",
                L"DebugSettings.LayoutCycleDebugBreakLevel defaults to None, reads back every level that is set, and is independent "
                L"of DebugSettings.LayoutCycleTracingLevel in both directions.")
        END_TEST_METHOD()
    };

} } } } } }
