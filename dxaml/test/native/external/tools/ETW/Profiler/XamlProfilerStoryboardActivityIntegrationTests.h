// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools { namespace ETW { namespace Profiler {

    class XamlProfilerStoryboardActivityIntegrationTests : public WEX::TestClass<XamlProfilerStoryboardActivityIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(XamlProfilerStoryboardActivityIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
            TEST_CLASS_PROPERTY(L"Hosting:Mode", L"WPF")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(StoryboardRunsStayDistinctAcrossTracingSessions)
            TEST_METHOD_PROPERTY(L"Description",
                L"With the Microsoft-Windows-XAML-Profiler provider enabled in a private in-process ETW session, a named storyboard "
                L"reports StoryboardActivity events with one storyboard id, its name and its pause/stop state for Begin, Pause, "
                L"Resume and Stop, and each Begin starts a new run. A run begun while tracing is off still counts for a storyboard "
                L"that was traced before, a storyboard first begun while tracing is off starts at the first run when it is traced, "
                L"and a traced storyboard that is released reports Destroyed with its id.")
        END_TEST_METHOD()
    };

} } } } } } }
