# Agentic staging pipelines

All staging pipelines are new YAML files under `build/AgentStaging/`. They are registered as new Azure DevOps
pipelines in the `\AgentStaging` folder of microsoft/WinUI (WI-35, a human step). No existing pipeline, template, Helix
script, workflow or variable is changed (spec section 31): the staging copies live in `build/AgentStaging/Templates/` and
`build/AgentStaging/Helix/`, and unchanged leaf templates are used from `build/AzurePipelinesTemplates/` by absolute
path (`/build/AzurePipelinesTemplates/...`).

## Pipelines

| Pipeline (file) | Trigger | Purpose |
| --- | --- | --- |
| `WinUI-Staging-Validation` | `0 4,10,16,22 * * *` (every 6 hours: 03:30, 09:30, 15:30, 21:30 IST) on `staging/agentic_signoff`, `always: true` (the plan skips an already-validated head) | Plan, Build (x64fre, arm64fre), BVT, change-specific tests, Finish (WI-34) |
| `WinUI-Staging-ShadowBvt` | `0 2,10,18 * * *` on `staging/agentic_signoff` | Phase-0 shadow BVT: builds x64fre and arm64fre, BVT on x64fre, no state writes (WI-39) |
| `WinUI-Staging-SyncMain` | `30 21 * * *` (03:00 IST) on `staging/agentic_signoff` | `agentstaging sync-main`: merge `main` into staging; skips when `main` is unchanged or staging is frozen (WI-40) |
| `WinUI-Staging-Promotion` | `30 2 * * 1-5` (weekdays 08:00 IST) on `staging/agentic_signoff` | `agentstaging promotion-cut` from the newest promotable LKG; skips while staging is frozen, when that LKG was already cut, while a promotion PR is open, or when the LKG adds nothing to `main` (`nothing to promote`, the LKG is then marked not promotable); pushes `promote/<ts>` as the LKG with `main` merged in (a draft PR on the LKG itself when that merge conflicts) and lists the staging PRs since the last promoted LKG; alerts the pipeline owner after 3 working days without a promotion (WI-49) |
| `WinUI-Staging-PromotionMonitor` | `*/10 * * * *` on `staging/agentic_signoff` | `agentstaging process-requests` (approved operator commands), then `promotion-monitor` (WI-52b): merges once approved, validated, all review threads resolved and every `promotionRequiredChecks` check green (never a draft); refreshes a conflicting promotion PR with `main` as an automatic amendment |
| `WinUI-Staging-Culprit` | Queued by agentstaging | `rank-suspects` (deterministic, in-repo), `probe-plan`, queues probe runs (WI-44) |
| `WinUI-Staging-Probe` | Queued by the culprit pipeline, on the staging head | Builds one staging commit (the `sha` parameter) on the failing architecture with the current pipeline, runs the failing tests, `probe-record` (WI-44) |
| `WinUI-Staging-Revert` | Queued by agentstaging | `agentstaging revert-execute` for an incident, pushing as the Gatekeeper App (WI-47) |
| `WinUI-Staging-Dashboard` | `15,45 * * * *` on `staging/agentic_signoff` | `agentstaging dashboard-publish`: renders live status (PR board, runs, trend, LKG, promotion, incidents, notifications, overrides, machine pools) into the Azure DevOps "WinUI agentic signoff staging" dashboard (WI-55) |
| `WinUI-Staging-HealthCheck` | Manual | `agentstaging health-check`: posts a test card to the Teams webhook, writes and reads one state-store record, reads the staging branch with the GitHub token. Run after changing a secret or connection |

`WinUI-Staging-AgentReview.yml` is documented with the review work items.

### WinUI-Staging-Validation

Stages:

1. **Plan** (`PlanJob`): `python -m agentstaging --store <store> [--dry-run] validation-plan --head $(Build.SourceVersion) --out plan.json [--force]`,
   then `scripts/Set-PlanOutputs.ps1` sets output variables `plan.run`, `plan.changeTests`, `plan.changeTestsQuery`.
   When `run` is false every later stage is skipped. `plan.json` is uploaded as artifact `plan`.
2. **Build**: `Templates/WinUI-Staging-BuildWinUI-Stage.yml` with `pipelineKind: Staging` builds `Release_x64` and
   `Release_arm64` with `/p:PGOBuildMode=Off` and scenario apps (spec section 16: no x86, no chk). The same stage runs
   `Templates/WinUI-Staging-RepoChecks-Jobs.yml` on x64: **RegenCheck** (WI-37: `dxaml\xcp\runcodegen.cmd`, then
   `git diff --exit-code`) and **NonTaefTests** (WI-29: XamlCompiler unit tests, which include the codegen master
   comparisons, issue-triage Python tests, agentstaging unit tests, WinUIProfiler tests).
3. **Bvt**: `Templates/WinUI-Staging-RunTests-Stage.yml` with `CustomTaefQuery` `@BVT='True'` on Win11-25H2 for
   x64fre (arm64fre only with `arm64TestsEnabled`): DevTestSuite payloads plus the scenario BVT subset (only the scenario apps that the scenario
   tests in `test/bvt/bvt-manifest.json` need, `scripts/Select-ScenarioBvtPayload.ps1`).
4. **ChangeTests** (scheduled mode only, when the plan has selectors): the same stage template with the query from
   `plan.changeTestsQuery`, both architectures, test jobs capped at 30 minutes. It runs in parallel with Bvt.
5. **Finish** (`always()`, when the plan ran): merges all leg results into `results/<arch>/leg.json` and
   `results/summary.json`, runs `python -m agentstaging --store <store> [--dry-run] validation-finish --plan plan.json
   --results <dir> --run-id $(Build.BuildId) --url <build url>`, and fails the run unless every leg passed (binary
   result, spec section 19). A green run whose head adds nothing to the current `main` (`git merge-tree` of `main` and
   the head equals main's tree: only syncs since the last promotion) still becomes the LKG for validation windows and
   culprit search, but is recorded with `promotable: false` (`sync-only: no changes beyond main`). Without
   `git merge-tree --write-tree` (git < 2.38) or `main`, it is treated as promotable with a warning.

Parameters:

| Parameter | Default | Meaning |
| --- | --- | --- |
| `mode` | `scheduled` | `verify-branch`: queued on a revert branch; Build + BVT only, `--dry-run` state writes and `--force`, no LKG, posts GitHub commit status `staging-verify-branch` with the Gatekeeper token |
| `force` | `false` | Passes `--force` to `validation-plan` |
| `validationIntervalHours` | `6` | 1 to 4 or 6. Exported as `AGENT_STAGING_VALIDATION_INTERVAL_HOURS`. The cron runs every 6 hours (a run takes about 5 hours); for 1 to 4 hours edit the cron hours field (for example `0 */4 * * *`) |
| `arm64TestsEnabled` | `false` | arm64 is build-only, as in `main`. `true` also runs the BVT on arm64 (needs a Win11-25H2 arm64 image, WI-36); LKG and the run result never require arm64 tests |
| `arm64Win11_25H2Image` | `Win11-25H2-pro-arm64` | `ImageOverride` demand for the arm64 test jobs in `WinDevPool-Arm64` (placeholder name until WI-36) |
| `runRepoChecks` | `true` | Run RegenCheck (whitespace-only differences are ignored) |
| `runNonTaefTests` | `false` | Also run NonTaefTests. Off by default: inside OneBranch network isolation the XamlCompiler unit tests lack the compiler package and the WinUIProfiler tests can't restore from their public feed. The Python tests run on every staging PR in GitHub CI. `main` runs none of these |

Concurrency: `lockBehavior: runLatest` plus an **Exclusive Lock** check on variable group
`AgentStaging-ValidationLock`, which only the Plan job references in scheduled mode. A newer run waiting for the lock
cancels older waiting runs, so runs coalesce instead of queueing. ADO holds the lock per stage, so the authoritative
one-run-at-a-time guard is the store lock taken by `validation-plan` (it returns `run: false` while another run holds
it) and released by `validation-finish`, also when recording the run fails. An unreleased lock is taken over at once
when the holder's ADO run has completed; it is never taken over while that run is still active, however long it takes;
and only when ADO can't be asked does it fall back to expiring after 6 hours.

Plan contract read by `Set-PlanOutputs.ps1`:
`{ "run": bool, "reason": str, "headSha": sha, "lkgSha": sha, "selectors": [str], "window": [StagingCommit], "lockRunId": str }`. `lockRunId` is the run that holds the store lock for this plan; `validation-finish` records nothing (exit 1) unless that run still holds it, so a retried Finish after another run took the lock changes no state. Every Finish claim rewrites the lock under its ETag, so it competes atomically with a takeover. Actions run one at a time and each is dropped from the run record's `pendingActions` once it ran; the lock is released only after all of them. Each claim refreshes the lock age, and a release is an ETag write that never touches another run's lock. A Finish of the same run may take the lock back while it still names that run (released or not), or when it is released and `lastRunId` still names that run (released by a Plan as `plan-skip`; the state is read after the lock, and a refused claim writes nothing). After a Plan takes the lock it first runs the actions left pending by the last recorded run, so a takeover never loses them. Every recorded action carries a durable `actionKey` (run id and index) and `actionAt`; Culprit and Revert get it as the `actionKey` parameter and are not queued again when a run queued since `actionAt` already has that key. With the same results already recorded it only runs the remaining actions. New results for an already recorded run (jobs rerun after Finish) are refused: queue a new validation run (`/staging run-now`) instead. LKG tagging accepts a tag that already points at the same commit. Under `--dry-run` (verify-branch) `lockRunId` is empty and not checked. After taking the lock, `validation-plan` re-reads the state and skips (releasing the lock) if the head was validated meanwhile.
When `selectors` is missing, the union of `window[*].tests` is used. A selector starting with `@`, `(` or `NOT` is a
TAEF expression; anything else is a test name (`@Name='<name>'`).

### Test runs, retries and flaky tests (WI-32, WI-32a, WI-33)

- `Templates/WinUI-Staging-CreateTestPayload-Job.yml` adds `staging_x64fre` / `staging_arm64fre` legs for
  DevTestSuite and ScenarioTestSuite on Win11-25H2 (today DevTestSuite payloads are x86chk only). The static
  `RunTestsInHelix-UnitTests.proj` work item is not used because it ignores the TAEF query.
- `Templates/WinUI-Staging-RunTestPassOnPipeline-Job.yml` passes `buildPlatform`/`buildConfiguration` per arch,
  uses `WinDevPool-Test` (x64, `Win11-25H2`) and `WinDevPool-Arm64` (`arm64Win11_25H2Image`), and sets
  `rerunPassesRequiredToAvoidFailure: 1` and `WINUI_STAGING_TEST_ATTEMPTS: 3`.
- `Helix/GenerateHelixWorkItems-Staging.ps1` wraps the unchanged `Helix/GenerateHelixWorkItems.ps1` and points each
  work item at `RunHelixWorkItem-Staging.cmd`, which runs `Helix/RunHelixWorkItem-Staging.ps1`: a copy of
  `Helix/common/test/RunHelixWorkItem.ps1` with 3 attempts in total (run, one rerun, `/Loop:1`) instead of 1 + 1 + 9,
  any pass passes the test, and tests that passed only on a retry get a `Flaky=true` trait in `testResults.xml` and an
  entry in `flaky_tests.json` (spec section 20).

### leg.json

Every build, test, payload and check job writes a fragment with `scripts/Write-LegResult.ps1` (always, even when the
job failed or was canceled) and uploads it as build artifact `leg_<kind>_<arch>_<jobId>_<attempt>`. Finish merges them
(latest attempt per job) into one file per architecture:

```json
{ "arch": "x64fre", "build": "pass|fail|skipped", "bvt": "pass|fail|skipped", "changeTests": "pass|fail|none",
  "failures": [{ "test": "", "arch": "", "signature": "", "attempts": 3, "passes": 0, "message": "" }],
  "buildErrors": [{ "arch": "", "file": "", "line": 0, "message": "" }],
  "infraReason": "", "flaky": [{ "test": "", "arch": "", "attempts": 2, "passes": 1 }] }
```

`flaky` is an optional extension. Build errors come from the job's timeline error issues. RegenCheck reports into
`build` and NonTaefTests into `bvt` (x64fre). A missing expected result, a canceled job, a failed payload job or a
BVT/change-test stage that selected no tests sets `infraReason`. Test results are expected only when the whole Build
stage succeeded (every architecture and every check), so a build failure on one architecture is not hidden behind a
missing-test reason on another. Finish also reads the job outcomes from the build timeline
(`Write-LegResult.ps1 -CheckJobOutcomes`): an otherwise passing run fails as infra when any job failed, was canceled or
was abandoned (a lost agent or test shard publishes no fragment), or when the timeline can't be read. Any failure
fails the run.

### Other pipelines

| Pipeline | Parameters | Notes |
| --- | --- | --- |
| ShadowBvt | `arm64TestsEnabled`, `arm64Win11_25H2Image`, `taefQuery` (`@BVT='True'`) | Publishes `shadow-results` (leg.json per arch) and runs `agentstaging --dry-run validation-finish` with a synthetic plan |
| Probe | `incidentId`, `sha`, `tests` (selectors separated by `;`), `archs` (`x64fre`, `arm64fre`, `x64fre,arm64fre`), `includeScenarioTests` | Queue on the staging head: the YAML, templates and tools are the head's, and the build and payload jobs switch the product sources to `sha` (`scripts/Use-ProbeSources.ps1`, which keeps `build/AgentStaging` at the head). The Plan stage fails unless `sha` is the checked-out commit or one of its ancestors. arm64 probes also build x64fre (its TAEF tools generate the work items). The probe merge expects no BVT leg (`Write-LegResult.ps1 -SkipBvt`). Result: build failure = `unbuildable`, test failure = `fail`, otherwise `pass`; infra problems (including a failed source switch, reported through `STAGING_INFRA_REASON`) are not recorded. `probe-plan` passes the failing tests as bare TAEF names (reports prefix tests run in the WPF or Win32Explicit host with `WPF.` / `Win32Explicit.`) and queues each top suspect and its parent (the LKG is the first commit's parent), and the top suspect's later commits newest first (head counts as failing); a culprit is confirmed only when every later commit has a result, and never for a sync merge. Then `agentstaging --store <store> probe-record --incident <id> --sha <sha> --result <r> --tests-run results/summary.json`; a `pass` is recorded only when every failing test of the run, with its host prefix, is in the summary's `changeTestsRun` |
| Culprit | `incidentId`, `lkgSha`, `runId`, `promotionPr`, `maxProbes` (3), `actionKey` (set by the action that queued it) | Runs `culprit-input` and `rank-suspects` (writes `ranked.json`; an incomplete ranking falls back to window order), then `probe-plan --incident <id> --ranked ranked.json --out probe.json` and `scripts/Start-StagingProbes.ps1` queues probe runs through the Pipelines REST API with `System.AccessToken`. Probe tests are the failing tests by name, or one class selector per test class when the names would not fit the `cmd` line (8191 characters). The LKG is the first probe target; tests that fail the same way at the LKG are pre-existing and are not probed again. probe.json: `{ "probes": [{ "sha", "tests", "archs", "includeScenarioTests" }], "lkgSha", "preExisting" }`. `probe-record` classifies each failing test from the probe's `summary.json` as `fail` (same signature), `different-failure` or `pass`, and derives the commit's result without the pre-existing tests |
| Revert | `incidentId`, `actionKey` (set by the action that queued it) | `revert-execute`; the Gatekeeper token is put in the `origin` URL inside the step and removed afterwards |
| SyncMain, Promotion, PromotionMonitor | none | `checkout` with `fetchDepth: 0` and `fetchTags: true` where history is needed (validation-plan, sync-main, promotion-cut, culprit, revert); validation Finish also checks out full history (it merges the green head into `main` with `git merge-tree` to tell a sync-only LKG), and PromotionMonitor deepens its shallow checkout only to refresh a conflicting promotion PR. Promotion and PromotionMonitor push `promote/*` as the Gatekeeper App (token in the `origin` URL inside the step, as Revert does) |

## Python steps

`Templates/WinUI-Staging-AgentStagingCli-Steps.yml`: `UsePythonVersion` 3.12 (agentstaging uses only the standard
library; no package is installed),
`pwsh build/AgentStaging/scripts/Get-GatekeeperToken.ps1 -AppId ... -PrivateKeyPem ... -SetPipelineVariable` (sets
secret `GATEKEEPER_TOKEN`; PowerShell 7), and the state store credential, chosen at run time from `$(AgentStagingStore)`:

- `adogit://...` store: the job's `System.AccessToken`, passed to every script as `SYSTEM_ACCESSTOKEN`. No Azure CLI.
- `azuretable:...` store (phase 1 only): an `AzureCLI@2` step on service connection `AgentStaging-Azure` gets
  the token (`az account get-access-token --resource https://storage.azure.com/`). Its condition skips it for an
  `adogit:` store, and its script exits early for anything but `azuretable:` (in case the condition can't read the
  secret variable).

Global CLI flags go before the subcommand:
`python -m agentstaging [--store S] [--dry-run] <command> ...`. With `toolsRef` set (Probe uses
`staging/agentic_signoff`), `build/AgentStaging` and `.github` are extracted from that branch into the agent temp
directory and the CLI runs from there, so a run queued on an older commit records with the current tools and store format.
Probes are queued on the staging head, so they also use the current pipeline YAML.
Each python step gets:

| Env | Source |
| --- | --- |
| `PYTHONPATH` | `build/AgentStaging` |
| `GATEKEEPER_TOKEN` | Get-GatekeeperToken.ps1 |
| `SYSTEM_ACCESSTOKEN` | `$(System.AccessToken)`; also the `adogit://` state store credential |
| `AGENT_STAGING_STORE`, `AGENT_STAGING_STORE_TOKEN` | `$(AgentStagingStore)`; the AzureCLI step (azuretable store only) |
| `TEAMS_WEBHOOK_URL` | variable group |
| `STAGING_VALIDATION_PIPELINE_ID`, `STAGING_SYNC_PIPELINE_ID`, `STAGING_PROMOTION_PIPELINE_ID`, `STAGING_CULPRIT_PIPELINE_ID`, `STAGING_REVERT_PIPELINE_ID` | variable group; ADO definition ids, set after registration |
| `ADO_DEFAULT_ASSIGNEE` | variable group; corporate identity that ADO tasks fall back to |
| `STAGING_GIT_NAME`, `STAGING_GIT_EMAIL` | variable group; author and committer of sync merge and revert commits (build agents have no git identity). Use a GitHub noreply address; defaults to `winui-agent-staging` when unset |

## Variables and secrets

New variable group **`AgentStaging-Secrets`** (no existing variable group is used):

| Variable | Secret | Purpose |
| --- | --- | --- |
| `GATEKEEPER_APP_ID` | no | Gatekeeper GitHub App id |
| `GATEKEEPER_PRIVATE_KEY` | yes | Gatekeeper App private key (PEM) |
| `AgentStagingStore` | yes | State store: `adogit://dev.azure.com/<organization>/<project>/<repository>/refs/heads/<branch>` (private Azure Repos repository), or `azuretable:<account>/<table>` until the migration |
| `TEAMS_WEBHOOK_URL` | yes | Teams notifications |
| `STAGING_*_PIPELINE_ID` (5) | no | Definition ids of Validation, SyncMain, Promotion, Culprit, Revert |
| `ADO_DEFAULT_ASSIGNEE` | no | Default ADO task assignee |
| `STAGING_DASHBOARD_ID` | no | Azure DevOps dashboard that `WinUI-Staging-Dashboard` publishes to |
| `STAGING_DASHBOARD_TEAM` | no | Team that owns that dashboard (a team dashboard lists under the team; empty for a project dashboard) |
| `STAGING_TRACKING_ISSUE` | no | GitHub issue number whose slash-command comments the dashboard lists as overrides |

Variable group **`AgentStaging-ValidationLock`**: empty, with an Exclusive Lock check. Build pipelines also use the
existing `WinUI-Variable-Library` and `WinUI-InternalFeed` groups read-only, as the PR pipelines do.

Service connection **`AgentStaging-Azure`** (Azure Resource Manager, workload identity) with Storage Table Data
Contributor on the staging storage account (WI-10). Used only while `AgentStagingStore` is an `azuretable:` store;
phase 2 removes it.

## State store repository

The state lives on a branch of a **private** Azure Repos Git repository (design:
[architecture](architecture.md#state-store-backends)), never in the public GitHub repository.

1. Create an empty private Git repository in the project the staging pipelines run in (for example
   `<project>/<state-repository>`). Add no branch policies to the state branch: pushes come from the build identity
   and must not need reviews or builds.
2. Grant the build identity, on **that repository only**: *Contribute* and *Create branch* (Read is inherited). Leave
   *Force push* and *Bypass policies* unset. Which identity runs the jobs depends on the project setting **Limit job
   authorization scope to current project for non-release pipelines**: on (recommended), it is
   `<project> Build Service (<organization>)` and the repository must be in the same project; off, it is
   `Project Collection Build Service (<organization>)`.
3. If the project setting **Protect access to repositories in YAML pipelines** (also called *Limit job authorization
   scope to referenced Azure DevOps repositories*) is on, `System.AccessToken` reaches only repositories the job
   references, and the store gets HTTP 401/403/404. Either keep it off for this project, or add the state repository
   as a `resources.repositories` entry with `uses: repositories` on the staging jobs (a follow-up change; it names the
   repository in YAML).
4. Set `AgentStagingStore` to `adogit://dev.azure.com/<organization>/<project>/<state-repository>/refs/heads/state`.
   The first write creates the branch. Run `WinUI-Staging-HealthCheck` to check access.

## State store migration

Phase 1 moves existing state from Azure Table Storage to the state repository. Flipping `AgentStagingStore` is the
only switch.

1. Set up the [state store repository](#state-store-repository) (steps 1 to 3).
2. Stop every writer. The kill switch is not enough: the Promotion Monitor keeps processing slash commands (so the
   switch can be released), and that writes state. Instead, disable the staging pipelines that write state, so
   nothing is queued, scheduled or triggered during the copy: `WinUI-Staging-PromotionMonitor`,
   `WinUI-Staging-Validation`, `WinUI-Staging-SyncMain`, `WinUI-Staging-Promotion`, `WinUI-Staging-Culprit`,
   `WinUI-Staging-Probe`, `WinUI-Staging-Revert`, `WinUI-Staging-ShadowBvt` and `WinUI-Staging-HealthCheck`
   (Pipelines > the pipeline > ... > Settings > *Disabled*, or set the definition's `queueStatus` to `disabled`
   through the REST API). Wait until none of them has a running or queued run. Slash commands posted from now on are
   not lost: the comment cursor is part of the copied state, so the monitor handles them once, from the new store,
   after step 6.
3. From a clone of this repository, with an Azure Storage token for the account and an Azure DevOps token that can
   push to the state repository (an Entra token, or a PAT with *Code (read and write)*):

   ```powershell
   $env:PYTHONPATH = 'build/AgentStaging'
   $env:AGENT_STAGING_STORE_TOKEN = az account get-access-token --resource https://storage.azure.com/ --query accessToken -o tsv
   $env:ADO_TOKEN = '<Azure DevOps token or PAT>'
   $from = 'azuretable:<account>/<table>'   # the current AgentStagingStore value
   $to = 'adogit://dev.azure.com/<organization>/<project>/<state-repository>/refs/heads/state'
   python -m agentstaging store-copy --from $from --to $to --dry-run
   python -m agentstaging store-copy --from $from --to $to
   python -m agentstaging store-copy --from $from --to $to   # expect: 0 new and 0 changed records
   ```

   `store-copy` is idempotent: equal records are skipped and changed ones are replaced with compare-and-set, so it
   can be rerun after an interruption. It writes up to 200 records per push. The last run must report 0 new and 0
   changed records; otherwise something still writes, so go back to step 2.
4. Set `AgentStagingStore` in variable group `AgentStaging-Secrets` to the adogit URL.
5. Enable `WinUI-Staging-HealthCheck` and run it (its store check writes and reads a record in the new store).
6. Enable the other pipelines disabled in step 2. The Promotion Monitor then catches up on slash commands posted
   during the cutover.

To roll back, use the same sequence in the other direction: disable the state writers and wait for them to drain
(step 2), copy the newer records back with `store-copy --from <adogit> --to <azuretable>` until a run reports 0 new
and 0 changed records (step 3), set `AgentStagingStore` back to the `azuretable:` value (step 4), then re-enable
HealthCheck and the other pipelines (steps 5 and 6). Phase 2, after a stable period, removes
`AzureTableStore`, the `AzureCLI@2` step, the `AgentStaging-Azure` service connection and the storage account.

## Registration (WI-35, human step)

1. Create variable groups `AgentStaging-Secrets` and `AgentStaging-ValidationLock` (add the Exclusive Lock check to
   the latter) and service connection `AgentStaging-Azure`. Authorize them only for the `\AgentStaging` pipelines.
2. Create each pipeline in folder `\AgentStaging` from the GitHub repo microsoft/microsoft-ui-xaml, YAML path
   `build/AgentStaging/<file>.yml`, default branch `staging/agentic_signoff`. Name it as the file without `.yml`.
3. All schedules are on `staging/agentic_signoff` because ADO reads a schedule from the YAML on the scheduled
   branch; SyncMain still merges `origin/main`, and ShadowBvt runs on staging, which matches `main` until agent PRs land.
4. Set the five `STAGING_*_PIPELINE_ID` values from the new definition ids.
5. Grant the project build service identity: Queue builds on `\AgentStaging` pipelines (Culprit queues Probe;
   process-requests queues Validation, SyncMain, Promotion, Culprit and Revert) and on `WinUI-GitHub-PR` (the
   PromotionMonitor reruns failed jobs); Edit work items in the staging area paths (ADO tasks); Edit on the
   "WinUI agentic signoff staging" dashboard and Reader on the agent pools the staging jobs use (WinUI-Staging-Dashboard).
6. Run ShadowBvt manually once and check that `shadow-results` contains both architectures.

## Blockers and risks

- **WI-36** (optional): arm64 is build-only, as in `main`. arm64 tests need a Win11-25H2 arm64 image in
  `WinDevPool-Arm64`; set `arm64Win11_25H2Image` to its name if arm64 tests are enabled.
- **WI-10**: variable groups and the Gatekeeper App (and, until the migration, service connection
  `AgentStaging-Azure`) must exist before the python steps can run.
- The OneBranch build container has no internet, so `UsePythonVersion` fails there. Jobs that run Python (Plan,
  Finish, Record) use the hosted pool (`isCustom: true`, `Azure Pipelines`, `windows-2022`), as `main` does for CheckApiChanges.
- Still to verify in ADO (sandbox testing is epic E12): TAEF work-item discovery of arm64 DevTestSuite binaries with the x64 `te.exe`; the
  scenario app package names kept by `Select-ScenarioBvtPayload.ps1`; `runcodegen.cmd` in the OneBranch container.
- `@BVT='True'` needs the BVT test property; until it is set the BVT selects no tests and the run fails with an infra
  reason (by design, a BVT that runs nothing is not green).
- A failure in RegenCheck or NonTaefTests fails the Build stage and therefore skips BVT and change tests.
- The staging copies drift from their originals; the weekly drift job (spec section 31) updates only the copies.

## GitHub credential

`Get-GatekeeperToken.ps1` picks the first configured credential:

1. **Gatekeeper GitHub App** (`GATEKEEPER_APP_ID`, `GATEKEEPER_PRIVATE_KEY`, preferred): short-lived installation
   tokens and check runs; slash commands are polled.
2. **GitHub service connection**: the GitHub service connection the `\AgentStaging` pipelines are
   registered on (chosen at registration, not in YAML). Jobs that write to GitHub check
   out with `persistCredentials: true`, and the script reads the connection's token from the checkout's git config,
   the same credential `WinUI-SyncValidationBranch` pushes with. Results are commit statuses; slash commands are
   polled. Actions appear as the connection's account. The connection must not be backed by a personal access
   token (see [admin-setup.md](admin-setup.md#github-credentials)).

There is no bot PAT fallback (`STAGING_GITHUB_PAT` is not read).

Authorize the service connection for each `\AgentStaging` pipeline on its first run (or "Grant access permission
to all pipelines" on the connection). Jobs that don't write to GitHub (Validation plan, Probe, ShadowBvt) set
`needsGatekeeper: false`.
