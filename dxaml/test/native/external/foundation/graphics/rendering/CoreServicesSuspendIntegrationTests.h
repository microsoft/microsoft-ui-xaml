// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <Versioning.h>

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

    class CoreServicesSuspendIntegrationTests : public WEX::TestClass<CoreServicesSuspendIntegrationTests>
    {
    public:
        BEGIN_TEST_CLASS(CoreServicesSuspendIntegrationTests)
            TEST_CLASS_PROPERTY(L"BinaryUnderTest", L"Microsoft.UI.Xaml.dll")
            TEST_CLASS_PROPERTY(L"RunAs", L"UAP")
            TEST_CLASS_PROPERTY(L"Classification", L"Integration")
        END_TEST_CLASS()

        TEST_CLASS_SETUP(ClassSetup)
        TEST_METHOD_SETUP(TestSetup)
        TEST_METHOD_CLEANUP(TestCleanup)

        BEGIN_TEST_METHOD(ReleaseGraphicsDeviceOnSuspendRestoresContentOnResume)
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
            TEST_METHOD_PROPERTY(L"Description", L"With ReleaseGraphicsDeviceOnSuspend opted in, a suspend renders no frames and the resume raises CompositionTarget.SurfaceContentsLost (a plain suspend/resume does not), renders again and shows the content changed while suspended.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(DisplayOffBeyondResourceTimeoutSoftSuspendsUntilShown)
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
            TEST_METHOD_PROPERTY(L"Description", L"Turning the display off renders no frames; animations keep ticking at first, then stop once the background-resource timeout soft-suspends XAML while DispatcherTimers keep firing. Turning the display back on resumes animations and rendering.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(VisibleIslandKeepsRenderingWhenCoreWindowHidden)
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
            TEST_METHOD_PROPERTY(L"Description", L"With the core window marked hidden, a visibility notification re-enables rendering because the hosting island is visible; forcing XAML invisible stops it again and a later visible notification restores it.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(HiddenHostStopsRenderingOnlyWhenCoreWindowAlsoHidden)
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
            TEST_METHOD_PROPERTY(L"Description", L"Hiding the island's host window keeps rendering while the core window is visible; with the core window marked hidden, hiding the host window as well stops rendering, and showing it again resumes rendering.")
        END_TEST_METHOD()

        BEGIN_TEST_METHOD(IntlSettingChangeRemeasuresWholeTree)
            TEST_METHOD_PROPERTY(L"IsolationLevel", L"Method")
            TEST_METHOD_PROPERTY(L"Description", L"A WM_SETTINGCHANGE 'intl' notification to the host window re-measures the whole tree (an element directly below the root and one nested deeper) on the next frames and not again on later frames; idle ticks and an unrelated setting name re-measure nothing.")
        END_TEST_METHOD()
    };

} } } } } }