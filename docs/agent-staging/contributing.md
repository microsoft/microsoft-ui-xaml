# Contributing to the agentic staging branch

How to land a change in `staging/agentic_signoff` and what happens after it merges. For the design see
[README.md](README.md); for operators see [runbooks.md](runbooks.md).

## Who can submit

- Members or owners of the repository's GitHub organization, from a branch **in this repository** (forks are
  rejected).
- Automation accounts owned by the organization and listed in the `STAGING_AUTHOR_ALLOWLIST` repository variable. The
  allowlist may contain only such accounts, never outside collaborators or personal accounts.
- Agents run under a team member's account and follow the same rules as people.

## Open the PR

1. Branch from `staging/agentic_signoff` and open the PR **against `staging/agentic_signoff`**, not `main`.
2. Keep it within the intake limits: at most **1500 changed lines** and **40 files**. For a main sync conflict PR
   (`sync/main-*`) the limits apply only to its files whose content differs from `main` (staging's own conflict
   resolutions), not to main's content it brings in.
3. Add these lines to the PR description where they apply (they end up in the squash commit and drive validation and
   culprit search):

   | Line | Example | Used for |
   | --- | --- | --- |
   | `PR-Owner: @<login>` | `PR-Owner: @your-login` | Who gets the failure notification for this change (defaults to the author) |
   | `Tests: <selectors>` | `Tests: *.NumberBoxTests.ValidateRounding` | Change-specific TAEF tests run with the scheduled validation (comma-separated) |
   | `Depends-On: #<pr>` | `Depends-On: #12345` | Merge order and revert grouping |
   | `Agent:` / `Model:` | `Agent: coding-agent` | Agent PRs only: which agent and model produced the change |

4. Labels:
   - `staging-fix`: a fix for a current staging break (allowed while intake is frozen).
   - `revert`: a revert (allowed while intake is frozen).
   - `security-signoff`: required when the PR is flagged security-sensitive (security-related paths or wording).

Not accepted: edits that disable or skip tests, changes to existing pipelines or templates (new files under
`build/AgentStaging/` only), and banned words in the title or description.

Infrastructure PRs are infrastructure-only: a PR that touches any infrastructure path (`infrastructureOnly.infraGlobs`
in `.github/agent-staging/agent-review-policy.json`: `build/**`, `Helix/**`, `eng/**`, `.github/workflows/**`,
`.github/scripts/**`, `.github/policies/**`, `.github/agent-staging/**`, `docs/agent-staging/**` and root `*.yml`,
`*.cmd`, `*.ps1`) may contain only approved files (`approvedGlobs`: `build/AgentStaging/**`,
`.github/workflows/staging-*.yml`, `.github/agent-staging/**`, `docs/agent-staging/**`). If GitHub cannot return the
PR's complete changed-file list, `staging-intake-policy` fails rather than judge a partial list.

## Checks and sign-off

A PR merges only when all of these are green on its **latest commit**:

| Check | What it means |
| --- | --- |
| `license/cla` | The CLA is signed |
| `Validate area owners` | `.github/area-owners.yml` coverage is intact |
| `staging-intake-policy` | Size, author, branch, freeze, infrastructure-only and content rules above |
| `winui-agent-review/primary`, `winui-agent-review/verifier` | Agent reviewers (currently a placeholder that approves immediately) |
| `staging-human-signoff` | Every required human reviewer approved the latest commit (a required reviewer who authored the PR counts as signed off) |

The branch ruleset also requires an approval of the most recent push from the sign-off team. A new push dismisses
earlier approvals, so ask for re-approval after updating the PR. Merges are **squash only** and the PR must be up to
date with the branch ("Update branch").

## After merge

- **Validation every 6 hours** (03:30, 09:30, 15:30 and 21:30 IST) builds x64 and arm64 and runs the x64 BVT plus the change-specific tests of every PR merged
  since the last known good commit (LKG). arm64 is build-only, as in `main`. A green run tags a new LKG.
- **Weekdays at 08:00 IST**, when there is a new LKG and staging is not frozen, the newest LKG is proposed to `main` in a promotion PR that runs the full `main` pipeline and
  needs 2 human reviewers. It is the only PR into `main` that is merged with a merge commit.
- **Daily at 03:00 IST** `main` is merged into staging (skipped while staging is frozen).

## When validation fails

1. Build and BVT failures always fail the run: intake freezes (only `staging-fix` and `revert` PRs can merge), then
   the culprit search, revert and stall ladder follow. Change-specific test failures are checked against the LKG:
   - A change test that fails the same way at the LKG (same test, architecture and failure signature) is a known LKG
     failure: it does not fail the run, freeze staging or blame a PR. The evidence is kept on the LKG record and
     carried to the next LKG until the test runs and passes; there is no quarantine list.
   - A change test the LKG has no evidence for holds intake (`failurePolicy.holdWhileBaselinePending`, default true)
     while the LKG probe runs. If it fails the same way at the LKG the incident is resolved and staging unfrozen; if
     the LKG passes it, it is a regression and the culprit search and revert flow continue. Such a run never stalls
     staging on its own, and once the LKG has shown a regression later runs with that failure take the usual ladder.
   - Only a failure with the same signature counts as known; signatures keep HRESULTs and exception codes, and a
     failure without a signature never matches. Known failures from a test job that did not finish (canceled or
     abandoned) never pass a run: it is reported as an infrastructure failure.
   - The automatic verdict only lifts its own hold and never refreezes over an operator's `/staging unfreeze`; an
     operator's `/staging freeze` stays until `/staging unfreeze`.
2. The suspects are ranked and probed; the culprit's `PR-Owner` and the pipeline owners are notified in the staging
   Teams channel. The LKG is probed first: a failing test that fails the same way there is pre-existing (on main or
   in the test environment) and blames no staging PR; when the LKG fails differently or does not run a test, the first PR in the window is not blamed either. A probe only reproduces a failure when the test fails with the
   same signature; a different failure is reported for a human, never blamed. A new failure while staging is already
   frozen gets its own incident and culprit search.
3. Fix forward with a `staging-fix` PR before the next run, or the culprit (and PRs that depend on it) is reverted. In
   the current phase a revert needs an operator's `/approve-revert`.
4. Infrastructure failures only notify; they never freeze or blame.

## Slash commands (operators)

Post as a PR or issue comment, one command per line, followed by a short reason (required for kill-switch,
rollback, eject, invalidate, promotion amend and overrides). Only pipeline owners and operators can run them.

| Command | Effect |
| --- | --- |
| `/staging pause` · `/staging resume` | Stop or restart scheduled validation |
| `/staging freeze` · `/staging unfreeze` | Freeze or reopen intake |
| `/staging run-now` · `/staging sync` | Validate now · merge `main` into staging now |
| `/staging interval <1-4 or 6>` | Hours between validation runs |
| `/staging kill-switch on\|off <reason>` | Stop all staging automation |
| `/staging rollback <reason>` | Reset staging to the LKG |
| `/approve-revert <incident>` | Approve the proposed revert for an incident |
| `/eject #<pr> <reason>` | Remove a PR from the promotion batch |
| `/lkg invalidate <tag> <reason>` | Mark an LKG as not promotable |
| `/promotion resume` · `/promotion promote` | Resume promotion · run the promotion cut now (normal eligibility) |
| `/promotion amend <reason>` | On the open promotion PR: accept the review-fix commits pushed to it ([runbook](runbooks.md#amend-a-promotion-pr)) |
| `/agent-review override [primary\|verifier] <reason>` | Override an agent review verdict |
