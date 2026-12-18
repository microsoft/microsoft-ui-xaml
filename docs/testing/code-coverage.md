# Code coverage for WinUI tests (focused pass)

EXPERIMENTAL. This is a minimal, focused code-coverage pass - not the full nightly-wide flow.

We use Visual Studio **static instrumentation** (the `Microsoft.CodeCoverage.Console` /
`dotnet-coverage` engine). It is fast at run time and it handles our out-of-process TAEF setup,
where the product DLLs load in a separate packaged app process.

**What gets instrumented:** both `Microsoft.ui.xaml.dll` (the framework/core, "MUX") and
`Microsoft.UI.Xaml.Controls.dll` (the controls, "MUXC"). Each gets its **own independent session
id**, so its own dedicated named pipe, collector process, and raw `.coverage` files - there is
no shared listener between the two, and no possibility of one module's data mixing into the
other's report. The merge step reports each DLL on its own **and** both combined - see
[Viewing the results](#viewing-the-results).

**What gets exercised:** only `DevTestSuite`, on **Win10-RS5, x86, chk** - the single OS/flavor
combination with the largest Dev test population in the nightly matrix (~6,838 unique tests /
~6,853 executions). No `ScenarioTestSuite`, no other OS or architecture, no sample apps. The OS is
set by `coverageTestOS` on `WinUI-RunTests-Stage.yml` (default `Win10-RS5`); the payload and the
test job both follow it.

## Run it

### GitHub Actions-native PR proof (separate, narrow scope)

`.github/workflows/pr-native-coverage-proof.yml` runs on PR creation, reopening, and
every source-branch push targeting `main`. It builds the **exact event base SHA and
head SHA**, not the merge ref, on separate `windows-2025-vs2026` hosted runners.
Both use the same head-revision harness, Debug x64 build, Visual Studio native
coverage tool, and existing `Microsoft.UI.Xaml.Tests.Isolated.Associative` tests.

The test DLL instantiates real header-only WinUI production code. Static
instrumentation and a real TAEF run measure the tracked production headers under
`dxaml/xcp/components/associative/inc`, deduplicated by file and line.
**This is not MUX/MUXC runtime, graphical control, or full-suite coverage.**
It requires no Hyper-V VM, dedicated DevBox, long-lived credential, or collector
pipe ACL changes.

The comparison job writes an Actions summary with exact SHAs, covered/executable
counts, test counts, and percentage-point movement. Missing instrumentation,
zero/failed tests, empty executed production coverage, mismatched images/tools/test
counts, or missing artifacts make coverage **unavailable**, not zero or passing.
`native-coverage-base` and `native-coverage-head` artifacts retain raw `.coverage`,
Cobertura, per-production-line data, build/collector/test logs and provenance for
seven days.

All jobs have read-only permissions and checkout without persisted credentials.
The workflow **does not automatically comment on the PR**. Safe automatic comments
require a separately reviewed, trusted default-branch `workflow_run` reporter
that validates run/PR/revision identity and rejects stale/untrusted artifacts.
An agent-side manual evidence comment is not verification of that automation.

### Azure focused runtime pass

Queue the **WinUI-CodeCoverage** pipeline (`build\WinUI-CodeCoverage.yml`). The YAML has no schedule;
a recurring run (e.g. daily on `main`) is configured on the pipeline definition's Triggers
settings, as for Nightly. It extends the shared stages below with `collectCodeCoverage: true`; nothing
else in this repository turns that switch on. It:

1. Builds x86 chk only (`WinUI-BuildWinUI-Stage.yml` with `collectCodeCoverage: true`, which
   collapses the build matrix to a single flavor).
2. Builds the test payload for a single OS leg (`WinUI-CreateTestPayload-Job.yml` with
   `collectCodeCoverage: true`), instruments both `Microsoft.ui.xaml.dll` and
   `Microsoft.UI.Xaml.Controls.dll` in that payload (`Instrument-CoveragePayload.ps1`) - each
   with its own freshly-generated, independent session id - and bundles the VS coverage
   collector tool into the payload so the lab test agent (no VS/dotnet installed) can collect on
   its own.
3. Runs the Win10-RS5 Dev test slices with **one collector per instrumented module** attached
   (`RunTestPassSliceOnBuildAgent.ps1 -CollectCodeCoverage`, which auto-discovers every module's
   session from the payload), producing one `.coverage` file **per module, per slice**. They ride
   in each slice's test-output artifact under `CodeCoverage\Attempt<N>\`. If a re-run changes a
   slice's status (so the build has one artifact per status), the merge uses only the latest
   attempt that produced coverage (`Select-LatestCoverageAttempt.ps1`), so nothing is counted twice.
4. Merges every slice's `.coverage` file for every module in one pass
   (`WinUI-MergeCodeCoverage-Job.yml` + `Merge-CodeCoverage.ps1`), corrects the merged data
   (`Repair-CodeCoverage.ps1`, see [Why the numbers are corrected](#why-the-numbers-are-corrected)),
   keeps only source files tracked in git (see [Which source files count](#which-source-files-count))
   and leaves ETW / telemetry code out (see [ETW and telemetry code is not counted](#etw-and-telemetry-code-is-not-counted)),
   publishes Combined / MUX / MUXC line coverage and a function coverage report - see
   [Viewing the results](#viewing-the-results).

## Session ids: independent, auto-generated, auto-discovered

Every instrumented module gets its **own** session id, generated fresh (a random 16-hex-char
id) by `Instrument-CoveragePayload.ps1` at instrument time - there is no shared or
`Build.BuildId`-derived id passed through the pipeline. Each module's id is recorded in its own
discovery file in the payload: `_coverage-session-id-<ModuleStem>.txt` (e.g.
`_coverage-session-id-Microsoft.ui.xaml.txt` and
`_coverage-session-id-Microsoft.UI.Xaml.Controls.txt`).

`RunTestPassSliceOnBuildAgent.ps1` auto-discovers every such file in the payload and starts one
collector per module - own named pipe (`\\.\pipe\CodeCoverage.pipe.<session-id>`), own
`--output` file (`coverage-<machine>-slice<N>-<ModuleStem>.coverage`), own log files
(`_coverage-collector-<ModuleStem>.log`/`.err`). A fresh random id per instrument run can never
collide across builds; `RunTestPassSliceOnBuildAgent.ps1` still probes for a pre-existing
collector pipe before starting its own, as cheap defense against a stale collector left behind
by a retried attempt of the *same* build. Each module's collector setup/shutdown is wrapped in
its own try/catch (shutdown tolerates native stderr under Windows PowerShell 5.1), so a problem with one module's collector never prevents the other module's
collector from starting or being cleaned up (fail-open, per module).

## Viewing the results

Every run reports three views: **Combined** (all instrumented DLLs together), **MUX**
(`Microsoft.ui.xaml.dll`) and **MUXC** (`Microsoft.UI.Xaml.Controls.dll`).

- **Code Coverage tab** - the **Files** view has one top-level folder per DLL:
  `MUX - Microsoft.ui.xaml.dll` and `MUXC - Microsoft.UI.Xaml.Controls.dll`. Each folder shows
  that DLL's own coverage (expand it for its `dxaml\`, `controls\`, ... tree), and the
  **Overview** at the top is all DLLs together. Only source files tracked in git are shown - see
  [Which source files count](#which-source-files-count).
- **`coverage-report.html`** in the `MergeCodeCoverage_<attempt>` artifact - a single
  self-contained page with a **Module drop-down** (Combined / MUX / MUXC), a comparison table,
  and a collapsible, searchable folder tree for the selected view. Append `#view=<ModuleStem>`
  (e.g. `#view=Microsoft.UI.Xaml.Controls`) to open a specific view.
- **One standalone tree report per view**, in the same artifact folder:
  `Microsoft.ui.xaml.dll (build <BuildId>).html`,
  `Microsoft.UI.Xaml.Controls.dll (build <BuildId>).html` and
  `Combined - Microsoft.ui.xaml.dll + Microsoft.UI.Xaml.Controls.dll (build <BuildId>).html`
  (the date replaces `build <BuildId>` when `Merge-CodeCoverage.ps1` runs outside a pipeline).
  Each is a single offline page with KPI cards and a collapsible, searchable folder tree, so it
  can be shared or opened without downloading and re-merging the slice artifacts.
- **`Function coverage - Microsoft.ui.xaml.dll + Microsoft.UI.Xaml.Controls.dll (build <BuildId>).html`** -
  function-level coverage per DLL (see [Function coverage](#function-coverage)): a summary table
  and a folder / file / function tree with filters for uncovered functions and partially covered
  templates. Expand a template function to see its instantiations.
- The merge job's log (`Merge and correct code coverage`) prints all the numbers, and what the
  file filter excluded.

The same artifact (`out\CodeCoverage\`) also contains, per view, `corrected-per-file.csv` and
`corrected-summary.json` (under `Combined\` and `<ModuleStem>\`), a per-DLL
`corrected.cobertura.xml` with real source paths (for `reportgenerator` or other Cobertura
tools), `coverage-summary.csv`, `excluded-files.csv` (every source file left out, with the
reason), `excluded-lines.csv` (every ETW / telemetry line left out of a file that is otherwise
counted), `function-coverage.csv`, `function-instantiations.csv`,
`function-coverage-summary.json`, and `merged.coverage` (binary, unfiltered, opens in Visual
Studio).

A source file compiled into more than one DLL (typically a shared header) is counted **once** in
Combined but once **per DLL** in the per-DLL views, so the per-DLL totals need not add up to the
combined total. Both are correct for what they measure. The tab's Overview is the sum of the two
DLL folders, so it counts such files once per DLL; on one run that was 74.77% versus
74.83% for the deduplicated Combined view.

### Why the tab is laid out by folder

Azure DevOps recomputes the tab's numbers from the published per-file data, merging entries that
share a path, so publishing the DLLs as separate Cobertura packages still renders as one mixed
tree. The tab's other ways to split results don't work for this pipeline:

- the **Details** view's "Build configuration | Build platform" drop-down: `PublishCodeCoverageResults@2`
  always publishes an empty configuration/platform;
- the tab's **HTML report** toggle: the task generates it, but OneBranch does not let it attach
  the `Code Coverage Report_<buildId>` artifact;
- a build-summary section: OneBranch blocks `##vso[task.uploadsummary]` in this job.

Re-rooting each DLL's files under its own folder is what keeps them apart. The cost is that the
tab's paths no longer match the repository layout. Queue the pipeline with
`CoverageTabLayout: Combined` to publish real paths instead (all DLLs merged into one tree,
Overview = deduplicated Combined).

## Why the numbers are corrected

The native coverage merge engine (shared by `dotnet-coverage` and
`Microsoft.CodeCoverage.Console.exe`) does not consolidate duplicate `(file, line)` entries when
merging `.coverage` files from separate collector processes for the same DLL - exactly our
one-collector-per-slice setup. It appends another copy of each class's `<line>` elements per
input file, so anything that sums them (the tool's own printed summary, the merged Cobertura's
root `line-rate`, `reportgenerator`) overcounts and understates coverage. For example, one run's
raw merge claimed 65.6% for MUX while the Code Coverage tab showed the true 76.4%.

`Repair-CodeCoverage.ps1` applies the same dedup the ADO tab does: it groups every `<line>` by
`(source file, line number)` across all classes that map to that file (C++ template
instantiations create many classes per file) and keeps the highest hit count. It does this per
DLL (Cobertura package) and globally for Combined. Only corrected numbers are logged and
published.

## Which source files count

Every report and the Code Coverage tab count **only source files tracked in git** at
the built commit (`git ls-files` in the merge job). Left out, and listed in `excluded-files.csv`
with the reason:

- build output - `BuildOutput\`, `obj\` (C++/WinRT `.g.h`/`.g.cpp` stubs and projection headers,
  MIDL public headers, the ETW manifest header, WPP `.tmh` files). In MUXC this was ~54K lines,
  ~40% of its coverable lines;
- restored NuGet packages (Windows SDK, WIL, TestInProduction, ...);
- files outside the build's sources root (OS sources, intermediate directories) and anything else
  not tracked in git.

Generated files that are checked in (for example `controls\dev\Generated\*.properties.cpp`)
count. If `git ls-files` fails, the merge logs a warning and excludes only build output, NuGet
packages and files outside the sources root.

## ETW and telemetry code is not counted

ETW / telemetry code only runs when a trace session listens, so it measures the test machine's
tracing setup rather than the tests. The merge job leaves it out of every number - line and
function coverage, all views and the Code Coverage tab - deciding only from the source text at
the built commit (the checkout `-RepoRoot` points to) and the ETW manifests tracked in git, so
the same commit always gives the same result (`TelemetryFilter` in `CoverageTools.cs`):

- **telemetry-only files**, by path: `Telemetry\` folders, `*TypeLogging.cpp`/`.h`, MUXC's
  per-control `<Name>Trace.h` and `XamlTelemetry.h`/`.cpp` - listed in `excluded-files.csv` as
  `ETW/telemetry-only source file`;
- **blocks guarded only by an ETW enabled check**, e.g.
  `if (EventEnabledApiFunctionCallStart()) { XamlTelemetry::PublicApiCall(...); }` in every
  generated `*.g.cpp`, or `if (XamlProfilerTracing::IsProfilerEnabled()) { ... }` (the cached ETW
  provider state; also `XamlProfilerTracing::IsEnabled()`, `XamlTelemetry::IsEnabled()`) - the `if`
  line, the braces and the body;
- **ETW / telemetry statements** (all of their lines): `TraceLoggingWrite` and friends,
  `EventWrite*`, `XamlTelemetry::*`, `<Name>Telemetry::*`, `XamlProfilerTracing::*`, MUXC's
  `<NAME>_TRACE_INFO`/`_VERBOSE`/... macros, and `Trace<Event>(...)` / `EventWrite<Event>(...)`
  for every `<event symbol="...">` in a tracked `*.man` manifest;
- **trace-only `wil::scope_exit` declarations** (all of their lines) whose lambda makes only such
  calls, e.g. the stop event in `auto scopeExit = wil::scope_exit([&] { TraceApiPropertyGetValueStop(...); });`.

The last three are listed line by line in `excluded-lines.csv` (DLL, file, line, hits, rule). Code
that only looks like diagnostics but has other callers (e.g. `RenderingResourceDiagnostics` outside an
ETW guard, `stacktrace.cpp`) still counts. On nightly 167289611 this leaves out 8,316 lines (5,618 of them
covered): Combined line coverage 88.57% -> 88.90%. `Merge-CodeCoverage.ps1 -IncludeTelemetry`
counts telemetry like any other code; without a git checkout nothing is left out.

## Function coverage

`Build-FunctionCoverage.ps1` reads the raw merged Cobertura, which keeps one `<method>` per
compiled function, and applies the same file filter and ETW / telemetry exclusion (telemetry
lines are removed from every function; a function with only telemetry lines is dropped). Then:

- **Lambdas are dropped** (name contains `<lambda`), as the ES `IsProduct` filter does.
- **Duplicate entries are merged.** The merge engine repeats a method once per contributing
  slice; copies of the same function whose lines overlap are combined (max hits per line).
  Copies with disjoint lines are overloads (signatures are empty) and stay separate.
- **Template instantiations are merged into one function per definition** (same file, same name
  without template arguments, overlapping lines). A line counts as covered if any instantiation
  hit it. Most instantiations come from a few shared headers (`ComObject.h`, `ComPtr.h`,
  `ValueBoxer\Value.h`, `errorcontext.h`, ...), so counting each one separately would measure how
  widely those templates are used rather than how well the code is tested. The report keeps
  "x / y instantiations hit" and the instantiation list as a drill-down.
- A function is covered when at least one of its lines was hit.

The union of the functions' lines (lambdas included) equals the file-level line coverage.

## Wiring into the existing shared templates

Unlike a dedicated coverage-only copy of the RunTests stage, this pass reuses the **same**
`WinUI-RunTests-Stage.yml`, `WinUI-CreateTestPayload-Job.yml`,
`WinUI-RunTestPassOnPipeline-Job.yml`, and `WinUI-BuildWinUI-Stage.yml` that every other WinUI
pipeline (Nightly, PR, GitHubPR, Official, ValidateWindowsAppSDK) already uses. A single
`collectCodeCoverage` parameter (default `false` everywhere) gates every coverage-specific
behavior additively - every other pipeline that doesn't pass it sees no change at all.

## Files

| File | What it does |
|------|--------------|
| `build\WinUI-CodeCoverage.yml` | Pipeline entry point; turns `collectCodeCoverage` on for the shared stages and exposes `CoverageModules`, `CoverageModuleStems` and `CoverageTabLayout` |
| `build\AzurePipelinesTemplates\WinUI-BuildWinUI-Stage.yml` | `collectCodeCoverage: true` collapses the build matrix to a single x86 chk leg for every `pipelineKind` |
| `build\AzurePipelinesTemplates\WinUI-CreateTestPayload-Job.yml` | `collectCodeCoverage: true` collapses the payload matrix to a single OS leg, downloads product PDBs, and calls `CreateTestPayload.ps1 -CodeCoverage -CoverageModules ...` |
| `test\CreateTestPayload.ps1` | `-CodeCoverage` instruments the payload after building it (calls `Instrument-CoveragePayload.ps1`) |
| `Helix\common\pipeline\coverage\Instrument-CoveragePayload.ps1` | Instruments every copy of each configured module, one independent session id per module, and records each in its own discovery file |
| `build\AzurePipelinesTemplates\WinUI-RunTestPassOnPipeline-Job.yml` | `collectCodeCoverage: true` appends `-CollectCodeCoverage` to the slice runner and stages every module's raw `.coverage`/collector logs inside the job's existing artifact, under `CodeCoverage\Attempt<N>\` |
| `Helix\common\pipeline\RunTestPassSliceOnBuildAgent.ps1` | `-CollectCodeCoverage` auto-discovers every module's session from the payload and stands up one independent collector per module around the slice's `te.exe` runs |
| `Helix\common\pipeline\coverage\Set-CoveragePipeAcl.ps1` | Opens each collector's pipe (NULL DACL) so low-integrity `te.processhost` can connect; retries for ~15s if the pipe can't be opened yet |
| `build\AzurePipelinesTemplates\WinUI-RunTests-Stage.yml` | `collectCodeCoverage: true` runs a single test job on `coverageTestOS` (default `Win10-RS5` -> `RunTestsRS5`) instead of the regular OS jobs and appends the merge job; threads `coverageModuleStems` |
| `build\AzurePipelinesTemplates\WinUI-MergeCodeCoverage-Job.yml` + `Helix\common\pipeline\coverage\Merge-CodeCoverage.ps1` | Downloads every module's slice `.coverage` files, keeps the latest attempt of each slice (`Select-LatestCoverageAttempt.ps1`), merges them in one pass, lists the files tracked in git, and publishes to the Code Coverage tab (one folder per DLL by default) |
| `Helix\common\pipeline\coverage\Repair-CodeCoverage.ps1` | Applies the file filter and the ETW / telemetry exclusion (`-SourceRoot`) and dedups the raw merge by `(file, line)` per DLL and combined; writes `published.cobertura.xml` (layout per `-PublishLayout`), per-view CSVs/summaries, per-DLL Cobertura files, `excluded-files.csv` and `excluded-lines.csv` |
| `Helix\common\pipeline\coverage\New-CoverageHtmlReport.ps1` | Renders `coverage-report.html` (Combined / per-DLL drop-down, folder tree) from `Repair-CodeCoverage.ps1`'s output |
| `Helix\common\pipeline\coverage\Build-CoverageTreeReport.ps1` | Renders one standalone folder-tree page per view (`<DLL> (build <BuildId>).html`) from that view's `corrected-per-file.csv` |
| `Helix\common\pipeline\coverage\Build-FunctionCoverage.ps1` | Function coverage from the raw merge: the HTML report, `function-coverage.csv`, and `function-instantiations.csv` |
| `Helix\common\pipeline\coverage\CoverageTools.cs` + `CoverageTools.ps1` | Shared helpers: the file filter, the ETW / telemetry filter, C++ name handling and the function coverage core (C#, compiled with `Add-Type`), `Get-CoverageTrackedFile` (`git ls-files`) and `New-CoverageTelemetryFilter` |
| `Helix\common\pipeline\coverage\CoverageReports.Tests.ps1` | Pester tests for the file filter, the ETW / telemetry exclusion and function coverage |

## Known limitations / follow-ups

- Adding a third module requires updating `CoverageModules` (DLL filenames, as a YAML list) AND
  `CoverageModuleStems` (matching stems, as a YAML list) together on `WinUI-CodeCoverage.yml` -
  these two lists must stay in sync manually.
- `CoverageModules` must be a YAML **list**, never a space-separated string. It is joined with
  commas before being passed to `CreateTestPayload.ps1 -CoverageModules`, because PowerShell only
  binds multiple values to a `[string[]]` parameter when they are comma-separated. A
  space-separated value binds just the first DLL and silently spills the rest onto the next
  positional parameter (`-CoverageSessionIds`), which instruments one module and bakes a DLL name
  in as its session id. `CreateTestPayload.ps1` and `Instrument-CoveragePayload.ps1` now both
  reject that shape up front.
- Only `DevTestSuite` on x86/chk runs, on one OS (`coverageTestOS`, Win10-RS5 by default). No
  `ScenarioTestSuite`, no other arch.
- **`Microsoft.UI.Xaml.Controls.dll` (MUXC) needs extra link options to be instrumentable.**
  Static native instrumentation requires the CV + FIXUP debug streams. MUXC's **Debug** (`chk`)
  configuration did not emit them, so the instrumenter refused the binary with:

  ```
  Unable to obtain debug information. Link with the /PROFILE linker switch.
  ```

  and then **exited 0**, leaving the image untouched - a fully green run that produced a
  `.coverage` file with no data and a merged report with zero lines (observed on earlier runs
  from two different branches).

  MUX (`Microsoft.ui.xaml.dll`) was never affected because `dxaml\Xaml.NTLegacy.Cpp.targets`
  passes `/debugtype:cv,fixup,pdata` unconditionally. MUXC only passed `/debugtype:cv,fixup` in
  its **Release** configuration; Debug was the gap.

  Fixed by `/p:EnableCodeCoverageLinkOptions=true`, which the coverage build leg now sets
  (`coverageLinkMSBuildArg` in `WinUI-BuildWinUI-Stage.yml`). When set, MUXC's Debug link adds
  `/debugtype:cv,fixup` and disables incremental linking (the two are incompatible). It is
  **opt-in** rather than always-on so the local Debug inner loop keeps incremental linking and
  Nightly/PR/Official builds keep their current linker flags. To reproduce locally, build MUXC
  with `/p:EnableCodeCoverageLinkOptions=true` before running `CreateTestPayload.ps1 -CodeCoverage`.

  Both failure modes are also *loud* now: `Instrument-CoveragePayload.ps1` treats an
  exit-0-but-unsuccessful instrument as a module failure, and `Merge-CodeCoverage.ps1` warns when
  a module's corrected report contains no lines at all.
- `controls\dev\dll-chart` and `controls\dev\dll-tabular` follow the same Release-only
  `/debugtype:cv,fixup` pattern, so they would need the same treatment before they could be added
  to `CoverageModules`.
- No local-VM coverage path (out of scope for this pass).
- Fail-open: collector/pipe/slice problems log an ADO warning and skip coverage for that
  module/slice rather than failing the test run. The one exception is `CreateTestPayload.ps1`,
  which hard-fails (`exit 1`) if instrumentation itself fails at payload-build time - a broken
  instrumentation there would otherwise silently ship an uninstrumented/broken payload.

