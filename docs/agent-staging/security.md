# Agentic staging: artifacts, symbols and network

What the staging pipelines under `build/AgentStaging/` publish and which networks their jobs reach, taken from the
YAML. It covers containment only; for security fixes in the staging branch see [security-policy.md](security-policy.md).

## Summary

- **Destinations.** Every staging artifact is an Azure DevOps pipeline artifact of the run that produced it, in the WinUI
  project. No staging job publishes to a feed, a file share, a storage blob or another project.
- **Symbols.** No staging job publishes symbols to a symbol server, given the registration in
  [pipelines.md](pipelines.md) (from the GitHub repository). The Build stage reuses
  `build/AzurePipelinesTemplates/WinUI-BuildMUXProject-Steps.yml`, whose two `PublishSymbols@2` steps run only when
  `Build.Repository.Provider` is neither `GitHub` nor `GitHubEnterprise`, so they are skipped. Symbols stay in the run's
  `drop_*` artifact only.
- **ApiScan.** Every staging Build stage passes `runStaticAnalysis: false` and `globalsdl.apiscan.enabled: false`, so the
  `ob_sdl_apiscan_*` variables, including the symbol-server path in `ob_sdl_apiscan_symbolsFolder`, are not set and
  ApiScan does not read symbols.
- **Test payloads.** `CreateTestPayload.ps1` runs with `-SkipSymbols`, the scenario payload keeps only the BVT's apps
  (`Select-ScenarioBvtPayload.ps1`), and each test job downloads only its own payload artifact.

## Artifacts

All are pipeline artifacts of the same run. "OneBranch drop" means the OneBranch template publishes the job's
`ob_outputDirectory` under `ob_artifactBaseName` (or a generated `drop_*` name).

| Pipeline | Artifact | Source | Contents | Consumers | Can it be trimmed? |
| --- | --- | --- | --- | --- | --- |
| Validation, Probe, ShadowBvt | `drop_amd64fre`, `drop_arm64fre` | OneBranch drop of `BuildMUX` (`WinUI-Staging-BuildWinUI-Stage.yml`) | Build output without PDBs (`drop\`), `packaging\`, `Symbols\` (product and test-infra PDBs), `staging-leg\` (leg.json) | CreateTestPayload (product, GenXBF, Taef trees), Finish/Record (`staging-leg`), `Get-StagingLkg.ps1` (LKG build output for developers) | `Symbols\` is not used by any staging job; it is copied by main's shared step template and kept for debugging LKG builds and test crash dumps. arm64 drops are consumed by `Get-StagingLkg.ps1`. No change |
| Validation, Probe, ShadowBvt | OneBranch drop of `RegenCheck`, `NonTaefTests` | `WinUI-Staging-RepoChecks-Jobs.yml` | `staging-leg\` (leg.json) only | Finish | Minimal already |
| Validation, Probe, ShadowBvt | `<stage>DevPayload_<testOS>_<arch>`, `<stage>ScenarioPayload_<testOS>_<arch>` | OneBranch drop of `CreateTestPayload` / `CreateAppTestPayload` | `TestPayload\` (test binaries, product binaries for test, no PDBs), `helixworkitems\` (`.proj` work items) | `RunDev_*`, `RunScenario_*` jobs (one artifact each) | Minimal already: `-SkipSymbols`, BVT app subset, per-architecture download |
| Validation, Probe, ShadowBvt | `<stage>_<job>_<position>_<status>` | `PublishPipelineArtifact@1` in `WinUI-Staging-RunTestPassOnPipeline-Job.yml` | Test logs, sub-results, crash dumps from the test slice | People investigating failures, culprit search | Needed for diagnosis; no change |
| Validation, Probe, ShadowBvt | `leg_<kind>_<arch>_<jobId>_<attempt>` | `##vso[artifact.upload]` in `Write-LegResult.ps1` (non-OneBranch jobs) | One leg.json | Finish/Record | Minimal |
| Validation | `plan` | Plan job | `plan.json` (commit range, PR list, test queries) | Finish | Minimal |
| Validation | `staging-results` | Finish job | Merged leg results and `summary.json` | `validation-finish`, people | Minimal |
| Probe | `probe-results` | Record job | Merged leg results for the probed commit | Record step, culprit search | Minimal |
| ShadowBvt | `shadow-results` | Finish job | Merged leg results (dry run) | Measurement | Minimal |
| Culprit | `culprit` | Run job | `ranked.json`, `probe.json` | People, probe runs | Minimal |
| AgentReview | `agent-review-<attempt>` | `PublishPipelineArtifact@1` | `*-result.json` verdicts and `*.log` from the review harness; Cortex run directories are not copied | People | Minimal |

Dashboard, HealthCheck, PromotionMonitor, Promotion, SyncMain and Revert publish no artifacts.

## Network egress

| Job | Pool | Reaches |
| --- | --- | --- |
| `BuildMUX`, `RegenCheck`, `NonTaefTests`, `CreateTestPayload` | OneBranch container (`WindowsHostVersion` network `KS3`) | Only what OneBranch network isolation allows: Azure DevOps (artifacts, internal NuGet feeds through `NuGetAuthenticate`), the template repositories, the container registry. `NonTaefTests` also tries PyPI and the WinUIProfiler public feed, which isolation blocks (why `runNonTaefTests` is off) |
| `RunDev_*`, `RunScenario_*` | `WinDevPool-Test`, `WinDevPool-Arm64` (custom pools) | Azure DevOps (artifact download and publish, test results, build artifacts API, `UpdateUnreliableTests`). Pool network policy applies, not OneBranch isolation |
| Plan, Finish, Record and every non-OneBranch pipeline (Culprit, Dashboard, HealthCheck, PromotionMonitor, Promotion, SyncMain, Revert) | Microsoft-hosted `windows-2022` | Python from `UsePythonVersion`, PyPI (`pip install` of `build/AgentStaging/requirements.txt`, optional), Azure Resource Manager and Azure Table Storage (`AzureCLI@2` token, state store), `api.github.com` and `github.com` (statuses, comments, PRs, labels, pushes), Azure DevOps REST (runs, timelines, work items, dashboards, queueing), the Teams Workflows webhook |
| AgentReview | `AgentReviewPool` | Python from `UsePythonVersion`, PyPI, `api.github.com` and `github.com` (checks, statuses, comments), the `gim-home/winui-cortex` checkout through `AgentStaging-Cortex`, and the model service the review harness calls |

`Get-StagingLkg.ps1` runs on a developer machine and downloads `drop_*` artifacts from Azure DevOps.

## Operator checks

These depend on live settings that the YAML cannot show. Recheck after changing a pipeline's registration or pool.

1. **Registration provider.** Each `\AgentStaging` pipeline is registered from the GitHub repository. A run of
   Validation, Probe or ShadowBvt shows both `Publish ... symbols to internal symbol server` steps as skipped. If a
   pipeline is ever registered from an Azure DevOps mirror, those steps run and publish to the project's symbol
   server; do not register them that way.
2. **Artifact access.** The `\AgentStaging` pipelines inherit project permissions. Confirm that only the WinUI
   project's members can read their artifacts (no public project, no extra "View builds" grants), since `drop_*`
   contains PDBs and unsigned product binaries of unreleased changes.
3. **Retention.** Confirm the project's run retention for these pipelines. `Get-StagingLkg.ps1` needs the latest LKG
   run's `drop_*` artifacts, and LKG records are kept for 14 days (`lkg.retention`), so retention must be at least as
   long, or the LKG run must be retained by hand.
4. **OneBranch network isolation.** In a Build stage log, confirm the container runs with network isolation (`KS3`)
   and that no staging change adds an allowlist entry.
5. **Test pools.** Confirm the network policy of `WinDevPool-Test` and `WinDevPool-Arm64` matches the one main's
   test runs use; staging adds no endpoints there.
6. **Hosted and review pools.** The Microsoft-hosted and `AgentReviewPool` agents have open egress. Keep secrets in
   `AgentStaging-Secrets` (secret variables) and confirm the review pool's identity has only the model entitlement
   and repository read it needs.
7. **No other destinations.** When a staging YAML change adds `PublishPipelineArtifact`, `##vso[artifact.upload]`,
   `PublishSymbols`, a feed push or a new endpoint, update this page in the same PR.
