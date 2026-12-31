# Agentic staging: admin setup

Steps that need an administrator. The code is in `staging/agentic_signoff`; nothing runs until these are done.
Order matters: the App (1) and Azure (2) come first because most later steps need their ids and secrets.

| # | Work item | Who | Step |
| --- | --- | --- | --- |
| 1 | WI-09 | A microsoft org owner / GitHub App manager (App), or the WinUI ADO project admin (service connection) | **Preferred: the WinUI Gatekeeper App.** Create it from `.github/agent-staging/gatekeeper-app-manifest.json` (Settings > Developer settings > GitHub Apps > New, or the manifest flow). Install it on `microsoft/microsoft-ui-xaml` only. Generate a private key; the pipelines exchange it for a one-hour installation token scoped to that repository. The App needs no webhook: slash commands are polled. **Until the App exists: the GitHub service connection** chosen when the pipelines are registered; its token is used through the checkout credential. Results are then commit statuses (#13195). Bot PATs are not used: do not create `STAGING_GITHUB_PAT`, and delete it from `AgentStaging-Secrets` if it exists. See [GitHub credentials](#github-credentials). |
| 2 | WI-08 | WinUI ADO project admin | **State store**: create a private Azure Repos repository in the staging pipelines' project and grant the build identity *Contribute* and *Create branch* on it only; mind the job authorization scope settings ([state store repository](pipelines.md#state-store-repository)). Set `AgentStagingStore` to `adogit://dev.azure.com/<organization>/<project>/<state-repository>/refs/heads/state`. Existing setups keep the resource group `rg-winui-agent-staging` (storage account, table `agentstaging`) until the [migration](pipelines.md#state-store-migration) is done; phase 2 deletes it. No change to existing resources. |
| 3 | WI-10 | WinUI ADO project admin | Service connections: `AgentStaging-Azure` (ARM, workload identity, *Storage Table Data Contributor* on the account; only while the store is Azure Table Storage) and `AgentStaging-Cortex` (GitHub, **read-only** access to `gim-home/winui-cortex` and nothing else; used only by `WinUI-Staging-AgentReview` to check out the review harness; see [AgentStaging-Cortex](#agentstaging-cortex)). Fill variable group `AgentStaging-Secrets` from steps 1, 2 and 5. Group `AgentStaging-ValidationLock` gets an *Exclusive Lock* check. |
| 4 | WI-35 | WinUI ADO admin (or grant "Create build pipeline" on `\AgentStaging`) | Register the pipelines below, then put their ids into `STAGING_*_PIPELINE_ID` in group `AgentStaging-Secrets`. |
| 5 | WI-04 | Owner of the target Teams channel | Add a Workflows "Post to a channel when a webhook request is received" flow; put its URL into `TEAMS_WEBHOOK_URL`. |
| 6 | WI-11 | Copilot/model admin | A service identity with model entitlement for the review pipeline; set `AgentReviewPool` to a pool running as it. |
| 7 | WI-12 | CLA bot owners | Allowlist the Gatekeeper App bot for `license/cla`. |
| 8 | WI-14, WI-15 | Repo admin, after step 1 | Apply the staging and LKG-tag rulesets below, then delete the interim staging ruleset. With the App, the bypass actor and the review checks' integration id are the App; with the service connection, the review checks are statuses (no integration id). |
| 9 | WI-16 | Repo admin, owner-approved | Add the promotion-only team as a pull-request-only bypass actor on the repository ruleset that keeps `main` squash-only (no other change to `main`). |
| 10 | WI-36 | Optional | arm64 is build-only, as in `main`, so no arm64 test image is needed. To add arm64 tests later, get a Win11-25H2 arm64 image in `WinDevPool-Arm64` with capacity for hourly runs, then run with `arm64TestsEnabled: true` (LKG still does not require them). |
| 11 | WI-55b | Step 2 owner | The live view is the Azure DevOps "WinUI agentic signoff staging" dashboard, published every 30 minutes by `WinUI-Staging-Dashboard` (set `STAGING_DASHBOARD_ID` and `STAGING_TRACKING_ISSUE`, grant the build service Edit on the dashboard). See [dashboard.md](dashboard.md). |
| 12 | — | Repo admin, owner-approved | For `/promotion amend` ([runbooks.md](runbooks.md#amend-a-promotion-pr)): turn on "Dismiss stale pull request approvals when new commits are pushed" on the `main` ruleset, and add the `promote/*` ruleset below so only pipeline owners and the pipeline identity can push to promotion branches. |

## GitHub credentials

`Get-GatekeeperToken.ps1` accepts only two credentials, in this order:

1. **Gatekeeper App** (`GATEKEEPER_APP_ID`, `GATEKEEPER_PRIVATE_KEY` in `AgentStaging-Secrets`): installation tokens
   expire after an hour and carry only the manifest's permissions on `microsoft/microsoft-ui-xaml`.
2. **The GitHub service connection the pipelines are registered on**, read from the checkout's git config
   (`persistCredentials: true`). Use a connection that authenticates as the *Azure Pipelines* GitHub App installation
   (short-lived installation tokens) or with OAuth; do not back it with a personal access token. To verify: Project
   settings > Service connections > the connection: the authentication scheme must not be "Personal access token".

There is no PAT fallback; with neither credential the job fails.

## AgentStaging-Cortex

`AgentStaging-Cortex` is a GitHub service connection that `WinUI-Staging-AgentReview` uses for one shallow,
read-only checkout of `gim-home/winui-cortex` (`persistCredentials: false`; nothing is pushed). It must be backed by
**either**:

- a GitHub App installed on the `gim-home` organization with *Only select repositories* = `winui-cortex` and the
  repository permission **Contents: Read-only** (plus the Metadata: Read-only that GitHub always grants); no other
  repository, organization or account permissions; **or**
- a fine-grained personal access token with resource owner `gim-home`, *Only select repositories* =
  `winui-cortex`, repository permission **Contents: Read-only** (plus the mandatory Metadata: Read-only), no
  organization or account permissions, and an expiry (rotate before it lapses).

Not allowed: OAuth ("Grant authorization", which carries the user's full access), classic PATs, write or admin
permissions, or access to any other repository.

Verify after creating or rotating it:

1. In GitHub, `gim-home` organization settings > GitHub Apps (or Personal access tokens > Active tokens): the App
   installation or token lists only `winui-cortex` and only Contents: Read-only and Metadata: Read-only.
2. With the credential, `git ls-remote https://github.com/gim-home/winui-cortex` succeeds and the same command for
   another `gim-home` repository fails (not found). For an App, `GET /installation/repositories` with an installation
   token lists only `winui-cortex`.
3. In ADO, the connection's authentication scheme is GitHub App or personal access token (not OAuth), and its
   Security > Pipeline permissions list only `WinUI-Staging-AgentReview` ("Grant access permission to all
   pipelines" is off).

## Pipelines (step 4)

Use the build definitions REST API (`POST …/_apis/build/definitions`) of the WinUI project, one per pipeline, folder
`\AgentStaging`, queue `Azure Pipelines`, repository `microsoft/microsoft-ui-xaml` (the GitHub service connection from step 1), default branch
`refs/heads/staging/agentic_signoff`, YAML `build/AgentStaging/<name>.yml`:

`WinUI-Staging-Validation`, `WinUI-Staging-AgentReview`, `WinUI-Staging-SyncMain`, `WinUI-Staging-Promotion`,
`WinUI-Staging-PromotionMonitor`, `WinUI-Staging-Culprit`, `WinUI-Staging-Probe`, `WinUI-Staging-Revert`,
`WinUI-Staging-ShadowBvt`, `WinUI-Staging-HealthCheck`.

```json
{
  "name": "WinUI-Staging-Validation", "path": "\\AgentStaging", "type": "build", "queueStatus": "disabled",
  "queue": { "id": <Azure Pipelines queue id> },
  "repository": { "id": "microsoft/microsoft-ui-xaml", "type": "GitHub", "name": "microsoft/microsoft-ui-xaml",
    "defaultBranch": "refs/heads/staging/agentic_signoff", "url": "https://github.com/microsoft/microsoft-ui-xaml.git",
    "properties": { "connectedServiceId": "<GitHub service connection id>",
                    "apiUrl": "https://api.github.com/repos/microsoft/microsoft-ui-xaml" } },
  "process": { "type": 2, "yamlFilename": "build/AgentStaging/WinUI-Staging-Validation.yml" }
}
```

Register them disabled and enable them once steps 1–3 are done. Grant the build service *Queue builds* on these
pipelines (process-requests queues them) and on `WinUI-GitHub-PR` for the promotion monitor's
"Rerun failed jobs".

## Rulesets (steps 8, 9 and 12)

Staging (replaces the interim ruleset): target `refs/heads/staging/agentic_signoff`; rules: deletion, non_fast_forward,
pull_request (0 approvals, dismiss stale reviews, require approval of the most recent push, squash only, required
reviewers: at least 1 approval from the sign-off team, which holds the required sign-off logins, on all files),
required_status_checks (strict) `license/cla`,
`Validate area owners`, `staging-intake-policy`, `winui-agent-review/primary`, `winui-agent-review/verifier` and
`staging-human-signoff` (GitHub Actions only, from the `Staging Merge Gate` workflow); bypass: the repository Admin
role (always), so the pipeline identity can push the daily sync merge and reverts. The pipeline identity must stay a
repository Admin.

`staging-intake-policy` enforces the infrastructure-only rule and fails closed, so it must stay required, with its
source set to GitHub Actions so no other app or status can satisfy it. A `pull_request` workflow runs the PR's copy of
its workflow file; to keep a PR from weakening its own check, require the check through a ruleset *Require workflows to
pass* rule that runs `.github/workflows/staging-intake-policy.yml` from `staging/agentic_signoff`, or keep
`.github/workflows/staging-*.yml` behind code-owner review by the sign-off team.

LKG tags: target `refs/tags/staging-lkg/*`; rules: creation, update, deletion; bypass: the repository Admin role.

Main (WI-16): every PR into `main` keeps its current policy (squash only, enforced by the repository ruleset; the
repository setting "Allow merge commits" is on only so that the ruleset bypass below can use it). The promotion
is the only true merge: once the promotion PR is approved and green, PromotionMonitor merges it through the PR merge API
with the `merge` method, bound to the approved head SHA. GitHub allows that method only for bypass actors: the
repository ruleset that limits `main` to squash gets one bypass actor, a dedicated team whose single member is the
pipeline identity, with `bypass_mode: pull_request` (bypass only when merging pull requests, never direct pushes). The
organization ruleset on the default branch (pull request required) is unchanged and satisfied, because the promotion is
still merged as a pull request. The merge-method audit (#13189) flags any merge-commit merge into `main` that is not a
`promote/*` PR opened and merged by a promotion identity.

Promotion amendments (step 12): review fixes are pushed to the open promotion PR and accepted with
`/promotion amend`. On the ruleset that protects `main` (pull_request rule), turn on "Dismiss stale pull request
approvals when new commits are pushed" so GitHub drops approvals given before an amendment; the Promotion Monitor
already ignores them (it counts only approvals submitted after the latest amendment), so this is defense in depth.
Add a ruleset targeting `refs/heads/promote/*` with rules creation, update (restrict updates) and deletion, and
bypass actors: the pipeline owners team and the pipeline identity (the identity creates the branch at the cut and
fast-forwards it when the Promotion Monitor refreshes a conflicting promotion with `main`), so nobody else can push to
a promotion branch. Because the bypass also skips main's other pull-request rules, the Promotion Monitor merges only
when every review thread is resolved and every check in `promotionRequiredChecks`
(`.github/agent-staging/pipeline-owners.json`) is present and successful; keep that list in step with main's required
checks.

## After setup

1. Enable the pipelines; run `WinUI-Staging-Validation` with `force: true` on the sandbox branch
   `staging/agentic_signoff_sandbox` (E12 tests T03, T04a).
2. Run `WinUI-Staging-ShadowBvt` for Phase 0 (WI-39) and write the measurement report (WI-60).
3. Phase gates WI-61/62/63 advance when their E12 tests pass.
