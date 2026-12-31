# Agentic staging branch

To submit a change, see [contributing.md](contributing.md).

Agent-authored PRs land in `staging/agentic_signoff` with a reduced, scheduled validation instead of the full
per-PR pipeline. Staging is promoted to `main` on weekdays, when there is a new LKG, through the existing, unchanged `WinUI-GitHub-PR` pipeline
plus two human area experts.

## Flow

1. **Intake (per PR, to `staging/agentic_signoff`)**: existing lightweight `main` checks plus two independent runs
   of the Cortex `winui-pr-review` workflow (primary and verifier). Both must approve; either can block.
   This applies to every PR into staging, agent- or human-authored: there is no human review at staging (humans
   review at promotion). PRs must come from branches in this repository by members or owners of the repository's
   GitHub organization or by the organization's automation accounts listed in
   the `STAGING_AUTHOR_ALLOWLIST` repository variable. Security-sensitive PRs also need the
   `security-signoff` label. Merges are squash-only.
   **Current setting:** the agent reviewers are a placeholder that approves immediately, and every PR also needs
   the human sign-off check `staging-human-signoff`: each login in the repository variable
   `STAGING_REQUIRED_SIGNOFFS` (a repository secret) must approve the PR's latest commit (a required login that
   authored the PR counts as signed off). Both come from the `Staging Merge Gate` workflow. Independently of any
   workflow, the staging ruleset also requires at least one approval from the sign-off team and approval of the
   most recent push by someone other than its pusher.
2. **Scheduled validation (every 6 hours: 03:30, 09:30, 15:30 and 21:30 IST; configurable to 1 to 4 hours)**: x64fre and arm64fre build plus the BVT
   (`test/bvt/bvt-manifest.json`, at most 50 tests) on Win11 25H2 x64fre over `LKG..head`. arm64 is build-only, as in `main`. A green run advances LKG.
3. **Failure handling**: an agent finds the culprit PR, notifies the PR owner and pipeline owners, and opens an
   ADO task. If no fix lands before the next run, the culprit and dependent PRs are reverted. BVT failures get
   3 attempts; infra failures only notify; 3 consecutive failed runs stall the pipeline until an operator
   resumes it.
4. **Sync (03:00 IST)**: `main` is merged into staging (skipped while staging is frozen).
5. **Promotion (weekdays 08:00 IST, only from a new LKG while staging is not frozen)**: a PR from LKG to `main` (true merge, not squash) runs the full `WinUI-GitHub-PR`
   pipeline, the agent batch review and 2 human reviewers picked from `.github/area-owners.yml`. The authors of the
   promoted PRs are requested as reviewers too and notified on their own PRs, but their approvals do not count toward
   the 2. At most one promotion PR is open at a time.

## Hard requirement

Existing pipelines, templates, Helix scripts, workflows and variables are not modified. Staging infrastructure
lives only in new files:

| Path | Contents |
| --- | --- |
| `.github/agent-staging/` | Review policy and owner configuration |
| `.github/workflows/staging-*.yml` | Staging-only GitHub workflows |
| `build/AgentStaging/` | Staging pipeline templates and scripts |
| `docs/agent-staging/` | This documentation |
| `test/bvt/` | BVT manifest |

The `Staging infra checks` workflow enforces this with
`python build/AgentStaging/scripts/agent_staging_checks.py guard --base <base-sha>`.

## Configuration

| File | Purpose |
| --- | --- |
| `.github/agent-staging/agent-review-policy.json` | Review runs, size limits, security-sensitive paths, Cortex review roster |
| `.github/agent-staging/pipeline-owners.json` | Roles, schedules (IST) and failure policy |
| `test/bvt/bvt-manifest.json` | BVT test list and architectures |

Validate locally:

```powershell
python -m unittest discover -s build/AgentStaging/scripts/tests -v
python build/AgentStaging/scripts/agent_staging_checks.py validate
python build/AgentStaging/scripts/agent_staging_checks.py guard --base origin/main
```

See also [security-policy.md](security-policy.md), [security.md](security.md) (artifacts, symbols and network) and [pipeline-owner-runbook.md](pipeline-owner-runbook.md).

More: [architecture.md](architecture.md), [runbooks.md](runbooks.md), [pipelines.md](pipelines.md), [admin-setup.md](admin-setup.md), [dashboard.md](dashboard.md).

Public docs rule: Markdown in this area must not contain secrets, credentials, personal data or internal identifiers (service connection or subscription GUIDs, ADO group/pipeline/work item ids, internal URLs). `agent_staging_checks.py validate` enforces it in `Staging infra checks`.
