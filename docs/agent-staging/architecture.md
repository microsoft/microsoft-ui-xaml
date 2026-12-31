# Agentic staging: architecture and module contracts

This is the implementation contract for the staging infrastructure. The design rationale lives in the
proposal (tracked in the internal ADO deliverable). The runtime is:

- **Policy core** (`build/AgentStaging/agentstaging/`, Python 3.12, standard library only; the pipelines
  install no packages and `test_stdlib_only` fails on a third-party import): deterministic decisions with unit tests.
  No module except `store`, `adogit_store`, `clients` and `cli` performs I/O.
- **ADO pipelines** (`build/AgentStaging/*.yml`, registered under `\AgentStaging`): scheduled validation,
  sync, promotion, monitor and probe jobs. They call `python -m agentstaging <command>`.
- **GitHub workflows** (`.github/workflows/staging-*.yml`): per-PR intake checks on PRs into staging.
- **GitHub identity**: the Gatekeeper GitHub App (preferred: short-lived installation tokens, check runs) or, until it exists, the GitHub service connection the pipelines check out with. No bot PAT is used. Without the App, results are commit statuses (`action_required` is reported as failure, "Action required: ..."). Either way, slash commands are read by polling comments every 10 minutes (`process-requests`).
- **State** (`agentstaging.store`): a branch of a private Azure Repos repository (`AdoGitStore`, see below) or,
  until the migration is done, Azure Table Storage (`AzureTableStore`); `FileStore` in tests and dry runs. State is
  never kept in the public GitHub repository: it holds incidents, audit actors and reasons, failure details and
  Azure DevOps links.
- **Cortex** (gim-home/winui-cortex): `winui-pr-review` (primary and verifier runs) and the Agency
  culprit-ranking workflow. Checked out read-only through `AgentStaging-Cortex` (Contents: read on that repository
  only; see [admin-setup.md](admin-setup.md#agentstaging-cortex)).

Existing pipelines, templates, Helix scripts and workflows are never modified (hard requirement).

## Shared contracts

`agentstaging/models.py` defines every record exchanged between modules: `StagingCommit`,
`ValidationRun`, `TestFailure`, `LkgRecord`, `PipelineState`, `Incident`, `AuditEntry`, `Finding`,
`ReviewRun`, `CheckVerdict`. Modules accept and return these dataclasses (or their `to_dict()` form at
process boundaries). Time is always passed in as `now: datetime` (UTC).

`agentstaging/store.py` provides `Store` with `get`, `create`, `replace` (compare-and-set on etag),
`list`, `append` and `update(table, key, mutate, default)`. Tables: `state` (key `pipeline`),
`incidents` (key = incident id), `lkg` (key = tag), `audit` (append-only), `promotions` (key = branch),
`locks`.

### State store backends

`--store` (or `AGENT_STAGING_STORE`, from secret variable `AgentStagingStore`) selects the backend:

| Spec | Backend | Token |
| --- | --- | --- |
| `adogit://dev.azure.com/<organization>/<project>/<repository>/refs/heads/<branch>` | `AdoGitStore` (`adogit_store.py`) | `SYSTEM_ACCESSTOKEN` (pipelines), else `ADO_TOKEN` or `AGENT_STAGING_STORE_TOKEN`; Entra tokens as Bearer, PATs as Basic |
| `azuretable:<account>/<table>` | `AzureTableStore` (phase 1 only) | Azure Storage: `AGENT_STAGING_STORE_TOKEN` |
| `file:<dir>` | `FileStore` | none |

The organization, project and repository come only from `AgentStagingStore` (URL-encode spaces as `%20`); the code
and docs name none.

**AdoGitStore** keeps each record as `<table>/<url-quoted key>.json` in the tree of the branch tip of a private Azure
Repos repository, over the Azure DevOps Git REST API (`api-version=7.1`) with `urllib` only:

- **Etag and compare-and-set**: a record's etag is its blob object id. Every write is one push
  (`POST .../_apis/git/repositories/<repository>/pushes`) whose `refUpdates[0].oldObjectId` is the head it read, so
  Azure DevOps applies it only if the branch has not moved; otherwise the push fails with HTTP 409 (TF401028). The
  store then re-reads the head and checks the record's object id again: an unchanged record is retried on the new
  head (writers to different records never conflict, up to 20 attempts with jittered backoff); a changed one raises
  `ConflictError`, and `Store.update` re-reads and retries as for every backend. The first write creates the branch
  (`oldObjectId` all zeros); a concurrent creator is handled the same way. Content is pushed base64-encoded, so the
  stored bytes, and so the object id, are exactly what the store computed.
- **Calls**: a read is one GET of the ref (`refs?filter=heads/<branch>`, exact name match) plus the commit, root
  tree, table tree and blob, each cached by object id for the life of the process, so re-reading an unchanged record
  is one call. `list` downloads uncached blobs as one zip per 100 (`POST .../blobs`). A write is one push (plus the
  reads above to check the etag). `store-copy` writes up to 200 records per push.
- **Recovery and retention**: the branch history is the audit trail and the backup; nothing is pruned. See
  [Restore the state store](runbooks.md#restore-the-state-store).
- **Locks and idempotency**: unchanged. The `locks` table and the action keys are ordinary records, so they keep
  their compare-and-set semantics.

**Migration (phase 1)**: `python -m agentstaging store-copy --from <azuretable spec> --to <adogit spec>` copies
every table (records already equal are skipped, so reruns are no-ops), then setting `AgentStagingStore` to the adogit
URL switches every pipeline ([steps](pipelines.md#state-store-migration)). Phase 2 removes `AzureTableStore`, the
`AzureCLI@2` step and the `AgentStaging-Azure` service connection.

## Modules

| Module | Work items | Public functions |
| --- | --- | --- |
| `intake.py` | WI-20, WI-20b | `evaluate_intake(pr: dict, policy: dict, state: PipelineState, banned_words: list[str]) -> CheckVerdict` |
| `review.py` | WI-24, WI-25b | `normalize_review(raw: dict, role: str, head: str, base: str, policy_hash: str) -> ReviewRun`; `decide(primary: ReviewRun, verifier: ReviewRun or None, policy: dict, now, started_at) -> tuple[CheckVerdict, CheckVerdict]`; `not_applicable(head) -> CheckVerdict`; `revert_only_verdict(diff_is_exact_inverse: bool, head) -> CheckVerdict` |
| `commands.py` | WI-25 | `parse_command(text: str) -> Command or None`; `authorize(cmd, actor: str, teams: dict[str, set[str]], owners: dict) -> tuple[bool, str]`; `apply_command(cmd, actor, store, now) -> AuditEntry` |
| `audit.py` | WI-57 | `record(store, entry: AuditEntry) -> str`; `export(store, since: datetime, until: datetime) -> list[dict]` |
| `incidents.py` | WI-41 | `open_or_attach(store, run: ValidationRun, now) -> Incident`; `transition(store, incident_id, to_state, by, reason, now) -> Incident`; `reconcile(store, head_sha: str, merged_prs: set[int], now) -> list[Incident]` |
| `controller.py` | WI-46, WI-56 | `on_run_finished(state: PipelineState, run: ValidationRun, owners: dict) -> tuple[PipelineState, list[Action]]`; `resume(state) -> PipelineState`; `set_kill_switch(state, on: bool, reason) -> PipelineState`; `should_run(state, head_sha, now) -> tuple[bool, str]` |
| `lkg.py` | WI-38, WI-38a | `qualifies(run: ValidationRun) -> tuple[bool, list[str]]`; `make_record(run, now) -> LkgRecord`; `tag_name(now) -> str`; `latest_promotable(records) -> LkgRecord or None`; `invalidate(record, reason) -> LkgRecord`; `age_alerts(lkg_at, now) -> list[str]`; `retention(records, now, keep_days) -> list[str]` |
| `classifier.py` | WI-42 | `classify_run(run: ValidationRun, infra_signatures: list[str]) -> str`; `classify_failures(current: list[TestFailure], lkg: list[TestFailure]) -> dict[str, str]` (`regression`, `baseline`, `inconclusive`, `flaky`) |
| `bvt_admission.py` | WI-30 | `evaluate(test_stats: dict, frozen: set[str], now) -> dict` with `admit`, `provisional`, `demote`, `keep` lists |
| `culprit.py` | WI-44 | `probe_plan(window: list[StagingCommit], ranked: list[int]) -> list[int]`; `next_bisect(window, results: dict[str, str]) -> str or None`; `confirm(results: dict[str, str], window) -> dict` |
| `suspect_rank.py` | WI-44 | `rank(data: dict) -> dict`: deterministic suspect order from build errors, failing tests, stacks and areas (`culprit-input` document); probe order only, never proof |
| `revert.py` | WI-47, WI-48 | `dependents(window, culprits: set[int]) -> list[int]`; `plan_revert(window, culprits) -> dict`; `plan_rollback(window, lkg_sha) -> dict` |
| `promotion.py` | WI-49, WI-52, WI-52a, WI-54 | `should_cut(state, lkg, open_promotion, now, owners) -> tuple[bool, str]`; `promoted_commits(commits, ejected) -> list[StagingCommit]` (no syncs, ejected or reverted-in-window PRs); `build_manifest(lkg, commits, main_reverts) -> dict`; `render_pr_body(manifest) -> str` (with a *Conflicts with main* section when the merge with `main` conflicts); `amend(...)` and `refresh(record, from_sha, to_sha, title, now)` (amendments); `classify_promotion_failure(jobs: list[dict], main_status: dict) -> str`; `on_promotion_failure(record, kind, now) -> tuple[dict, list[Action]]` |
| `signoff.py` | WI-50 | `area_expert_signoff(changed_files, area_owners: dict, approvals: list[str], tier1_strict: bool) -> CheckVerdict` |
| `monitor.py` | WI-52b | `monitor_step(pr: dict, runs: list[dict], record: dict, now) -> list[Action]`; `on_promotion_merged(number, merge_sha, parents) -> tuple[dict, list[Action]]` (records `mergedAs`; a merge commit with fewer than 2 parents alerts the pipeline owners) |
| `notify.py` | WI-45 | `incident_notifications(incident, run, owners, area_tests) -> list[Notification]`; `ado_task_payload(incident, assignee, area_path, tags) -> list[dict]`; `teams_card(notification) -> dict`; `dedupe_key(incident, channel, stage) -> str` |
| `area_tests.py` | WI-28 | `areas_for_files(files, area_owners) -> list[str]`; `selectors_for_files(files, area_owners, area_tests) -> list[str]`; `ado_area_path(areas, area_tests) -> str` |
| `metrics.py` | WI-25c, WI-60 | `reviewer_metrics(reviews) -> dict`; `pipeline_metrics(runs, incidents, promotions) -> dict` |
| `clients.py` | adapters | `GitHub`, `AzureDevOps`, `Teams` thin REST clients (urllib), all injectable |
| `cli.py` | wiring | `python -m agentstaging <command>` used by pipelines and workflows |

`Action` is a `dict` with `type` (for example `notify`, `freeze`, `stall`, `disable-schedule`,
`create-ado-task`, `rerun-failed-jobs`, `merge`, `request-reviewers`, `comment`, `revert`, `tag-lkg`) and
type-specific fields. Modules return actions; `cli.py` executes them through `clients.py`.

## Decisions encoded in the core

- Binary run result. Any build, test or infra failure fails the run (spec §19).
- Product failure 1: freeze intake (fix and revert PRs only), start the culprit search, notify. Failure 2:
  revert the culprit and dependents (`/approve-revert` until Phase 3). Failure 3: stall.
- Infra failures notify only, never freeze or blame, but count toward the stall (spec §21).
- BVT and change-specific tests: 3 attempts, any pass passes (flagged flaky) (spec §20).
- LKG requires one run on exactly that SHA with the build green on x64fre and arm64fre, BVT green on x64fre and all
  change-specific selectors run on x64fre (spec §15). arm64 is build-only, as in `main`.
- Two reviewers: confirmed P0/P1 blocks, a disputed blocker or new P2 is `action_required`, verifier
  timeout stays pending (spec §4.2).
- Promotion: weekdays 08:00 IST from the newest promotable LKG, only if it was never cut and staging is not frozen; no overlapping promotion PRs; true merge by the pipeline
  identity (a pull-request-only ruleset bypass), while every other PR into `main` stays squash-only.
- Promotion base and branch: the manifest is the first-parent window after the LKG of the last merged promotion
  (merge base with `main` only as a fallback), without sync merges, ejected PRs and PRs reverted in the window. The
  `promote/<ts>` branch is a merge commit (first parent the LKG, second the current `main` head), so the PR diff is
  exactly what staging adds even when `main` and staging have several merge bases; on a conflict it is the LKG itself
  in a draft PR that lists the conflicting files.
- No empty promotions: `validation-finish` records an LKG whose merge into `main` changes nothing
  (`git merge-tree --write-tree`, git >= 2.38; treated as promotable with a warning when unavailable) as not promotable
  (`sync-only: no changes beyond main`); the cut re-checks against the current `main` and skips (and retires the LKG)
  with `nothing to promote`.
- Merge gates the ruleset bypass would skip: all review threads resolved (fail closed when unreadable) and every
  `promotionRequiredChecks` check (pipeline-owners.json) present and successful; drafts are never merged.
- The monitor reruns failed promotion test jobs up to 2 times. Its only push is the refresh of a conflicting promotion
  PR with `main` (a fast-forward merge commit, at most one per poll), recorded as an automatic amendment that resets
  approvals and requires a new validated run; a conflicting refresh notifies the pipeline owners and stops refreshing.
