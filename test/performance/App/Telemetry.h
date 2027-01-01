// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

#pragma once

#include <cstdint>
#include <string>

namespace perf
{
    struct LaunchOptions
    {
        std::wstring Scenario;
        std::wstring RunId;
    };

    struct ActionResult
    {
        int32_t Id{};
        std::wstring Name;
        int64_t StartQpc{};
        int64_t StopQpc{};
        int64_t LayoutStopQpc{};
        int64_t FrameQpc{};
        int64_t ExpectedRows{};
        int64_t ActualRows{};
        bool OrderCorrect{};
        bool SelectionCorrect{};
        bool Succeeded{};
    };

    LaunchOptions ParseLaunchOptions();
    int64_t QpcNow();
    int64_t QpcFrequency();
    void RegisterProvider();
    void UnregisterProvider();
    void WritePhase(const LaunchOptions& options, const wchar_t* phase);
    void WriteFrameworkModules(const LaunchOptions& options);
    void WriteActionStart(const LaunchOptions& options, int32_t id, const std::wstring& name);
    void WriteActionStop(const LaunchOptions& options, const ActionResult& result);
    void WriteScenarioStart(const LaunchOptions& options, int64_t qpc);
    void WriteScenarioStop(const LaunchOptions& options, int64_t qpc, bool succeeded);
    void WriteFailure(const LaunchOptions& options, int32_t code, const wchar_t* message);
}
