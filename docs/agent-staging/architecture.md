# Agentic staging: architecture and module contracts

This is the implementation contract for the staging infrastructure. The design rationale lives in the
proposal (tracked in the internal ADO deliverable). The runtime is:

- **Policy core** (`build/AgentStaging/agentstaging/`, Python 3.12, stdlib plus PyYAML): deterministic
  decisions with unit tests. No module except `store`, `clients` and `cli` performs I/O.
- **ADO pipelines** (`build/AgentStaging/*.yml`, registered under `\AgentStaging`): scheduled validation,
  sync, promotion, monitor and probe jobs. They call `python -m agentstaging <command>`.
- **GitHub workflows** (`.github/workflows/staging-*.yml`): per-PR intake checks on PRs into staging.
- **GitHub identity**: the Gatekeeper GitHub App (preferred: short-lived installation tokens, check runs, webhook commands) or, until it exists, the GitHub service connection the pipelines check out with. No bot PAT is used. Without the App, results are commit statuses (`action_required` is reported as failure, "Action required: ...") and slash commands are read by polling comments every 10 minutes (`process-requests`).
- **State** (`agentstaging.store`): Azure Table Storage in production, `FileStore` in tests and dry runs.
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
| `promotion.py` | WI-49, WI-52, WI-52a, WI-54 | `should_cut(state, lkg, open_promotion, now, owners) -> tuple[bool, str]`; `build_manifest(lkg, commits, main_reverts) -> dict`; `render_pr_body(manifest) -> str`; `classify_promotion_failure(jobs: list[dict], main_status: dict) -> str`; `on_promotion_failure(record, kind, now) -> tuple[dict, list[Action]]` |
| `signoff.py` | WI-50 | `area_expert_signoff(changed_files, area_owners: dict, approvals: list[str], tier1_strict: bool) -> CheckVerdict` |
| `monitor.py` | WI-52b | `monitor_step(pr: dict, runs: list[dict], record: dict, now) -> list[Action]` |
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
- The monitor reruns failed promotion test jobs up to 2 times; it never pushes to the PR.
