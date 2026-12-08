// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#pragma once
#include "Telemetry.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>

namespace perf
{
    winrt::Windows::Foundation::IAsyncOperation<bool> RunScenarioAsync(
        winrt::Microsoft::UI::Xaml::Controls::TreeView treeView, LaunchOptions options);
}
