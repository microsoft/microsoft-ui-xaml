The contents of this directory and its subdirectories are used to build this repository in the lab. It includes both Azure Devops YAML pipeline definitions, scripts needed by the pipelines, and the specifications for the release Nuget packages.

## PR coverage (warning-only)

`WinUI-PRCoverage.yml` is a **separate** GitHub-backed Azure pipeline. It builds
x86 chk, instruments MUX and MUXC, runs DevTestSuite in 20 Win10-RS5 shards,
and publishes corrected Cobertura plus `PRCoverage_<attempt>` snapshots.
OneBranch publishes these artifacts automatically; a dependent snapshot job
copies only the compact snapshot from the exact merge-attempt artifact.
Normal PR validation is unchanged. Target-branch pushes to `main`, `winui3/main`
and `feature/*` generate baselines; PR creation/reopening/updates generate
candidate merge-commit measurements. Obsolete PR runs are auto-cancelled.
Tabular, managed compiler coverage and other OS/architecture combinations are
not measured by this initial configuration.

### Required deployment and security setup

These are administrator-owned prerequisites, **not** properties enforced by YAML:

1. Register `WinUI-PRCoverage.yml` in the WinUI Azure project using the approved
   `microsoft/microsoft-ui-xaml` GitHub service connection. Authorize the same
   governed templates, build dependencies and WinDevPool-Test images as the
   existing coverage pipeline. Confirm VS Enterprise coverage licensing. Configure
   fork builds to require trusted maintainer approval, **without secrets**, and
   explicitly authorize protected resources only after reviewing fork code.
   The existing build templates use internal feeds and variable groups: do not
   assume a public fork has safe/unrestricted access to those resources.
2. Register `WinUI-PRCoverage-Report.yml` as a second pipeline, default branch
   `refs/heads/main`, with no UI trigger override. It polls every 30 minutes.
   Do not add a same-repository pipeline-completion trigger: that can execute
   the producer's PR revision of the reporter YAML.
3. Create the secret variable group `WinUI-PRCoverage-Reporting`, authorize
   **only the reporter definition**, and configure its protected-resource
   **branch-control check** to allow only protected `refs/heads/main`, rejecting
   unknown protection status. Lock down who can modify the group, pipeline
   definition, checks and trusted source. A YAML condition is not a security
   boundary: never authorize this group for PR producers or all pipelines.
4. Configure an **exclusive lock check on that protected variable group**.
   The reporter stage uses `lockBehavior: sequential`, so concurrent
   scheduled/manual reporters cannot overwrite each other's newer results.
   Azure supports checks on variable groups, not just environments
   ([approvals and checks](https://learn.microsoft.com/azure/devops/pipelines/process/approvals)).
   This keeps the reporter a supported OneBranch build job rather than an
   unsupported native deployment job. Do not remove the lock or bypass checks.
5. Set the following group variables:

   | Variable | Value |
   |---|---|
   | `CoverageProducerDefinitionId` | Actual dedicated producer definition ID, not the nightly ID |
   | `CoverageTolerancePercentagePoints` | Owner-approved finite value from 0 to 100; no implicit default |
   | `CoverageGitHubToken` | **Secret** approved GitHub App installation token scoped to this repository, with pull request/issue comment write, checks write, and metadata/read access |
   | `CoverageReporterLogin` | GitHub login that owns the token's comments |

   Use an organization-approved credential lifecycle/rotation mechanism that
   refreshes short-lived installation tokens before they expire. A personal
   `gh` OAuth credential is not a substitute: a live Checks API probe returned
   `403 You must authenticate via a GitHub App` despite repository maintain access.
   Never put tokens in YAML, task descriptions or PR artifacts. The reporter receives
   the credential only through the protected group. Its Azure job identity needs
   read access to producer builds, artifacts, timelines and test results, not
   build-edit or repository-write permissions. Restrict job authorization to the
   current project. Test the chosen GitHub token type supports neutral check runs.
6. Keep these checks **non-required** in branch protection. Coverage regressions
   produce a neutral GitHub check and an updated warning comment, not a failing
   check or review requesting changes. Producer build/test failures remain visible;
   they are never suppressed to obtain a green coverage result.

### Baseline and comparison contract

Seed a successful producer run on each supported target branch after deployment.
The reporter accepts only the **exact current PR base SHA**, and only a candidate
whose two merge parents are that base SHA and the current head SHA. There is no
fallback to a stale ancestor, unrelated nightly, or local component-only pass.
If the base advances, rerun PR validation against the new merge revision and
ensure its exact-base measurement exists. Baselines are produced by target-branch
pushes, independently of PR runs, so initial bootstrap does not depend on a PR.

Keep baseline snapshots for the life of active PRs using Azure retention/retain
controls. An expired baseline yields **unavailable**, not a pass. The reporter
looks for PR runs completed within the last seven days; rerun validation for an
older inactive PR. It searches retained successful target-branch runs for an
exact baseline and retries unavailable comparisons on later scheduled polls.
Only the highest build ID per PR is considered. It verifies the current PR
base/head/merge before each write and never replaces a newer-build comment.

Snapshot validation requires the latest successful merge job and every shard's
latest successful job attempt, matching build identities, non-overlapping work
items, complete published tests, all required collectors, no collector errors,
and matching actual OS/tool versions. Explicitly empty shards are allowed, but
an entirely empty pass or nonempty shard with zero tests is unavailable. Test
failures, cancelled jobs, missing receipts/artifacts, custom selections and
incompatible collection-policy hashes are also unavailable. A failed latest
attempt is not replaced with an earlier successful measurement.

Comparison consumes real-path, corrected per-module Cobertura, deduplicating
headers across modules for combined totals. It uses the same tracked-source and
telemetry exclusions as the existing pipeline. Source roots are normalized, but
unexpected external paths are rejected. Ratios are weighted by executable line
counts, never averages of file percentages. Combined, module and affected
component decreases greater than the configured tolerance produce warnings;
exactly-equal threshold changes do not. File deltas are also reported.
New/deleted files have an unavailable before/after ratio where appropriate;
renames are detected with Git's similarity heuristic. Added/modified executable
line coverage intersects candidate executable lines with zero-context diff hunks,
not old line numbers. Non-executable changes have `n/a` changed-line coverage,
not 100%. Entirely uninstrumented files are not credited as covered.

The trusted reporter fetches Git objects but **never checks out or executes PR
code**. Its JSON/Markdown artifacts contain full file details and source SHAs;
the bounded PR summary links to those artifacts and both coverage runs.
The stable comment is identified by its marker and reporting identity; reruns
update it rather than posting duplicates. A neutral check is tied to the head
SHA and producer build ID. API/permission/reporting failures fail the reporter
visibly rather than fabricating a coverage result.

### Validation and operations

Run the focused comparison/reporting tests from the repository root:

```powershell
python -m unittest discover -s .\Helix\common\pipeline\coverage -p test_pr_coverage.py -v
```

The producer's `ValidateCoverageTools` stage runs these tests (including the
Windows PowerShell snapshot/ZIP round trip) and the slice runner's Pester tests.
The validation image needs Python 3.13 and Windows PowerShell with inbox Pester
3.4.0. For the runner tests locally, use Windows PowerShell:

```powershell
Import-Module Pester -RequiredVersion 3.4.0
$result = Invoke-Pester -Script .\Helix\common\pipeline\RunTestPassSliceOnBuildAgent.Tests.ps1 -PassThru
if ($result.FailedCount -gt 0) { throw 'Slice runner tests failed.' }
```

Before calling the rollout complete, validate expanded YAML in Azure, seed an
exact-base baseline, and attach real GitHub PR evidence for unchanged/increased
coverage, a deliberate decrease, unavailable/incomplete coverage, and a new head
commit/rerun. Verify fork approval and reporter resource checks, concurrent-run
serialization, normal PR matrix preservation and artifact links. Record exact
commands/run links, pool usage and observed duration on task 66419668. Local
tests or authored YAML alone do not satisfy that task's completion gate.

Instrumentation is expensive and target-branch pushes also build: assess pool
capacity and measured wall time before enabling broad triggers. The local skill
documents roughly 20-50 minutes for first-time MUXC instrumentation, **not a
measured guarantee for this pipeline**. The first live rollout must establish
actual end-to-end timing and designate a WinUI CI owner. No production runtime
or capacity measurement is claimed by this documentation.

## GitHub Actions PR runtime coverage

`pr-code-coverage.yml` adds the production runtime collection path, separate from
the six-test AssociativeStorage smoke workflow. It runs on PR creation and
commit updates against `main`, `winui3/main` and `feature/*`, and cancels obsolete
runs for the same PR. Existing Azure definitions and normal PR validation are
unchanged. Do not enable both Azure and Actions publishers for the same coverage
policy without assigning a single reporting owner.

The planner resolves **exact target and source SHAs**, not the synthetic merge
commit. Native `dxaml` changes select MUX/MUXC; `controls` changes select MUX,
MUXC and Tabular. Test changes rerun runtime coverage without counting test code
as production coverage. Build/coverage infrastructure changes also exercise the
runtime path. Two isolated Windows jobs build product/tests, instrument the
selected runtime DLLs and execute DevTestSuite. Both use the same harness,
architecture, test selection, coverage-tool version and OS/image; a mismatch is
unavailable, not a comparison. The runtime collector never falls back to the
small smoke suite.

This is **native production runtime coverage**, not whole-repository coverage.
Managed compiler code, Python/PowerShell tooling and other unsupported changed
code are explicitly listed as unmeasured; the check does not claim them covered.
Changed native source absent from the coverage data also makes the overall
result unavailable. Documentation-only changes are not applicable. A build or
test failure remains visible and cannot become a coverage pass.

The comparison reports weighted combined/module/component/file percentages,
covered/executable counts, percentage-point movement and added/modified
executable-line coverage. Headers shared across modules are counted once in
combined totals. Added/deleted/renamed files use their respective source paths.
Zero denominators are `n/a`, never 100%. The default warning tolerance is
**0 percentage points**, explicitly approved for this rollout. An owner can
configure `WINUI_COVERAGE_TOLERANCE_PP` as a finite repository variable from 0 to
100. A decrease strictly greater than that value warns; regressions do not fail
the comparison or block merging.
Keep the coverage workflow/check non-required in repository rules.

`pr-code-coverage-report.yml` is the privileged `workflow_run` reporter. **It
must be reviewed and deployed on protected `main` before automatic comments can
run.** It checks out only trusted `main`, independently resolves source changes,
validates producer workflow/repository/run/attempt/PR/revision identities and
reads bounded JSON ZIP artifacts in memory without extraction or execution.
Only this reporter receives `pull-requests: write` and `checks: write`, through
the built-in short-lived `GITHUB_TOKEN`; collection jobs have read-only access.
Never replace this with a write-enabled PR checkout or give a persistent
self-hosted runner to untrusted fork code.

The reporter maintains one bot-owned PR comment and a neutral head-SHA check.
It refuses stale revisions and older attempts/results. Missing/expired
collection yields unavailable; authentication/API errors remain failures.
Artifacts are named by run attempt and retained for 30 days. Both revisions are
collected in the current run, so there is no stale-nightly baseline fallback.
If the target advances, push an updated PR revision to collect the new pair;
rerunning an old event preserves that event's original SHAs.

The hosted image needs VS Enterprise native coverage, sufficient disk/RAM for
the complete build/test payload and a usable graphical test session. Its
six-hour job limit still applies. Before building either revision, the collector
checks for the Windows SDK 22621 debug CRT extension required by the test apps.
If missing, it acquires the official serviced 22621.5040 SDK, verifies its
Microsoft signature/version, bounds installation to 15 minutes and verifies the
installed extension manifest. Installer receipts and logs are retained with the
collection diagnostics; product SDK targets are not changed.
Capability/setup/build/test errors are
published as diagnostics, not hidden. The earlier successful smoke run proves
native instrumentation of AssociativeStorage headers only; it is **not**
evidence that full runtime collection or trusted automatic publication has
completed. Record actual production-run evidence on task 66419668 before
closing it.

Focused validation:

```powershell
python -m unittest discover -s .\Helix\common\pipeline\coverage -p 'test_*.py' -v
# PowerShell with Pester 5 or later:
Import-Module Pester -MinimumVersion 5.0 -ErrorAction Stop
$result = Invoke-Pester -Path .\.github\scripts\NativeRuntimeCoverage.Tests.ps1 -PassThru
if ($result.FailedCount -gt 0 -or $result.PassedCount -eq 0) { throw 'Runtime coverage collector tests failed.' }
```