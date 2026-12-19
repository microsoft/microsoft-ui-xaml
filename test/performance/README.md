# TreeView performance capture

This is an independent C++/WinRT desktop app. It constructs its UI in code and uses normal TreeView templates and public node APIs. It does not depend on another test app.

The x64 Release pilot has three scenarios:

| Scenario | Workload |
|---|---|
| BrowseWorkspace | Expand and collapse a folder with 2,000 children between two expanded 50-item branches. |
| LoadFolder | Add three batches of 100 prepared nodes to an expanded folder, yielding to rendering between batches. |
| RefreshFolder | Insert 50, remove 25, and replace 20 entries in a 500-entry folder, keeping the selected entry. |

Setup and warm-up are outside the measured actions. Each action verifies logical row order through the TreeView's actual list and checks selection. Data preparation and verification are not included in synchronous mutation time.

## Local use

Use an interactive Windows desktop, Visual Studio 2022 C++ tools, NuGet CLI, .NET SDK 10.0.403, and permission to record kernel ETW events. No security settings are changed. Each recording has its own WPR instance; cleanup never cancels another instance.

From the repository root:

```powershell
.\test\performance\Build-Pilot.ps1 -WinUIPackagePath <component.nupkg> -OutputDirectory .\BuildOutput\perf-payload
.\test\performance\Run-Pilot.ps1 -PayloadDirectory .\BuildOutput\perf-payload -OutputDirectory .\BuildOutput\perf-results -Scenario All
.\test\performance\tests\Reader.Tests.ps1 -PayloadDirectory .\BuildOutput\perf-payload -ResultsDirectory .\BuildOutput\perf-results
```

`-DependencySources` can supply additional local NuGet sources for the native SDK restore. Outputs must be fresh directories. The supplied WinUI component package is used exactly; an installed runtime is not a substitute.

The standalone managed reader references TraceEvent 3.2.6 directly and restores through the repository's root `nuget.config`, like the other CI projects. It does not depend on the profiler or add package feeds. The PR pipeline checks its dependencies with a clean cache before starting the framework build.

The PR stage consumes that run's `drop_amd64fre` component package, builds the payload separately, and runs it on one Windows 11 worker. Each scenario is a fresh process. Correctness/capture failures fail the job; timings are informational.

## Evidence and measurements

Each scenario saves its raw `trace.etl`, decoded `trace.json`, and WPR/reader logs. The run also saves payload/module identity, source/build information, tool/profile hashes, machine metadata, and JUnit results.

The reader decodes the ETL with TraceEvent. It requires complete matching app events, XAML activity, kernel process/image observations, no event loss, correct rows/selection, and the expected loaded framework paths and hashes. The app hashes the actual loaded modules before measurement. No app-written metrics sidecar is trusted.

`tests\PilotAcceptance.Tests.ps1 -WinUIPackagePath <component.nupkg>` also builds and runs all three scenarios, then independently checks the raw ETLs with Windows' `tracerpt.exe`. It does not require the profiler CLI.

`SynchronousMilliseconds` measures the public node mutation calls, excluding ETW writes, layout, and verification. `UpdateLayoutMilliseconds` measures the subsequent explicit `UpdateLayout` call. `ThroughNextRenderingCallbackMilliseconds` ends at the next rendering callback; it does **not** measure presentation to the display. Counts and durations are for that action, not whole-process startup. ETW instrumentation remains enabled during measurement.

Fresh processes reset process-local state, not OS/driver caches. This pilot does not establish a stable timing baseline, numeric slowdown thresholds, ARM64 coverage, or database ingestion.
