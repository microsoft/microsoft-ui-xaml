// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Common {

    // Waits until Xaml is idle and the system routes pointer input to what Xaml now shows. Use it instead of WaitForIdle
    // before injecting pointer input when a popup, flyout or menu has just opened or closed.
    //
    // WaitForIdle only waits for Xaml's own composition commit. The system picks the target for pointer input from the
    // frame that DWM composed last, so input injected before DWM has picked up the commit goes to the previous target, and
    // Xaml never sees it. The first DwmFlush can return for a frame that DWM started before the commit. The second one
    // returns after a whole frame that includes it.
    inline void WaitForIdleAndInputRouting()
    {
        test_infra::TestServices::WindowHelper->WaitForIdle();
        VERIFY_SUCCEEDED(::DwmFlush());
        VERIFY_SUCCEEDED(::DwmFlush());
    }

} } } } }
