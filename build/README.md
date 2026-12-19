The contents of this directory and its subdirectories are used to build this repository in the lab. It includes both Azure Devops YAML pipeline definitions, scripts needed by the pipelines, and the specifications for the release Nuget packages.

## PR coverage (warning-only)

`WinUI-PRCoverage.yml` is a **separate** GitHub-backed Azure pipeline. It builds
x86 chk, instruments MUX, MUXC and Tabular, runs DevTestSuite in 20 Win10-RS5 shards
on the prepared `WinDevPool-Test` client agents,
and publishes corrected Cobertura plus `PRCoverage_<attempt>` snapshots.
OneBranch publishes these artifacts automatically; a dependent snapshot job
copies only the compact snapshot from the exact merge-attempt artifact.
Normal PR validation is unchanged. Target-branch pushes to `main`, `winui3/main`
and `feature/*` generate baselines; PR creation/reopening/updates generate
candidate merge-commit measurements. Obsolete PR runs are auto-cancelled.
Managed compiler coverage and other OS/architecture combinations are not measured.
The selected reporting path is `pr-azure-coverage-report.yml`: a trusted GitHub
Action reads Azure evidence and uses its short-lived `GITHUB_TOKEN` to maintain
one bot comment and a neutral check. It polls every 30 minutes after producer
completion, including producer builds for each PR commit.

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
2. Deploy the reviewed reporter workflow and helpers to protected `main`.
   Create GitHub environment `winui-pr-coverage-reporting`, restricting deployment
   branches to protected `main`, and lock down environment/workflow administrators.
   The workflow has only scheduled/manual triggers, checks out only `main`, and
   serializes reporting runs. Never add a write-enabled PR checkout or run a
   candidate's scripts in this job. An unreviewed PR branch cannot be used to
   perform the first trusted automatic reporting run.
3. Use an approved Entra application with a federated identity credential for
   issuer `https://token.actions.githubusercontent.com`,
   audience `api://AzureADTokenExchange`, and exact subject
   `repo:microsoft/microsoft-ui-xaml:environment:winui-pr-coverage-reporting`.
   Add its service principal to the WinUI Azure DevOps project with only read
   access to producer builds, artifacts, timelines and test results. No Azure
   subscription role, build queue/edit, repository write, client secret or
   personal PAT is required by the reporter. Protect the environment and
   federation before enabling it.
4. Configure these GitHub environment variables:

   | Variable | Value |
   |---|---|
   | `WINUI_COVERAGE_AZURE_CLIENT_ID` | Approved federated application's client GUID |
   | `WINUI_COVERAGE_AZURE_TENANT_ID` | Application's tenant GUID |
   | `WINUI_COVERAGE_PRODUCER_DEFINITION_ID` | Actual dedicated producer definition ID, not nightly `206102` |
   | `WINUI_COVERAGE_TOLERANCE_PP` | Defaults to the approved `0` percentage points; otherwise a finite owner-approved value from 0 to 100 |

   Azure login exchanges the protected workflow's OIDC identity for a short-lived
   Azure DevOps resource token, kept only in the reporting process environment.
   The separate short-lived `GITHUB_TOKEN` creates neutral checks and bot comments.
   Missing configuration or authentication fails visibly; no personal credential
   is copied to Azure or GitHub CI.
5. Leave `WINUI_COVERAGE_BACKEND` unset for this Azure route. The unsuccessful
   standalone hosted collector and its `workflow_run` publisher now require
   `WINUI_COVERAGE_BACKEND=actions-experimental`; do not enable both publishers.
   Do not register `WinUI-PRCoverage-Report.yml` for this route. That older Azure
   publisher remains an alternative requiring its own protected, serialized
   variable group and an approved GitHub App installation-token lifecycle; it
   cannot use a personal `gh` OAuth token for Checks API writes.
6. Keep these checks **non-required** in branch protection. Coverage regressions
   produce a neutral GitHub check and an updated warning comment, not a failing
   check or review requesting changes. Producer build/test failures remain visible;
   they are never suppressed to obtain a green coverage result.

**Current rollout blocker:** existing coverage nightly build `168245073` failed
before product build/tests because GitHub checkout could not authenticate
(`could not read Username for 'https://github.com': terminal prompts disabled`).
The approved Azure GitHub service connection/checkout access must be repaired and
verified, not bypassed with a personal token. This failed nightly proves neither
prepared-client test completion nor valid coverage. The dedicated producer,
protected GitHub environment/federation, exact-base seed and live automatic
comment/check evidence are still deployment prerequisites, not completed work.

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
not 100%. The shared change planner makes unsupported changed code or changed
native source missing from the required before/after maps **unavailable**;
uninstrumented source cannot silently receive a no-regression result. This is
native runtime coverage, not whole-repository coverage.

Unlike the experimental standalone collector's literal source-head measurement,
Azure tests the PR **merge revision**. Reports label the exact baseline,
candidate merge and PR head separately. Both merge parents must match the
current target/source SHAs; no merge measurement is relabelled as literal
source-head coverage.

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
python -m unittest discover -s .\Helix\common\pipeline\coverage -p 'test_*.py' -v
```

The producer's `ValidateCoverageTools` stage and the GitHub reporter run these tests (including the
Windows PowerShell snapshot/ZIP round trip) and the slice runner's Pester tests.
The validation image needs Python 3.13 and Windows PowerShell with inbox Pester
3.4.0. For the runner tests locally, use Windows PowerShell:

```powershell
Import-Module Pester -RequiredVersion 3.4.0
$result = Invoke-Pester -Script .\Helix\common\pipeline\RunTestPassSliceOnBuildAgent.Tests.ps1 -PassThru
if ($result.FailedCount -gt 0) { throw 'Slice runner tests failed.' }
```

Before calling the rollout complete, validate expanded YAML in Azure, seed an
exact-base baseline, manually dispatch `WinUI Azure PR coverage reporter` from
`main`, and attach real GitHub PR evidence for unchanged/increased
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

## Experimental standalone GitHub Actions runtime coverage

`pr-code-coverage.yml` contains an experimental runtime collection path, separate
from the six-test AssociativeStorage smoke workflow. Collection and publication
are disabled unless `WINUI_COVERAGE_BACKEND=actions-experimental`. Three full
hosted attempts did not complete DevTestSuite; the six-test proof is not full
coverage. When explicitly enabled, it runs on PR creation and commit updates
against `main`, `winui3/main` and `feature/*`, cancelling obsolete runs for the
same PR. Existing Azure definitions and normal PR validation are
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