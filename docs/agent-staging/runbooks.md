# Agentic staging runbooks

All commands can be issued as a comment on any PR in microsoft/microsoft-ui-xaml or from the Staging Control
Center. Every command needs a reason, is authorized against `.github/agent-staging/pipeline-owners.json` and is
written to the audit log. Times are IST. Manual actions outside IST working hours wait for the next working day;
automatic actions (notify, revert after approval, stall) run at any time.

## Validation failed (product)

1. **Failure 1.** Intake is frozen (only `staging-fix` and `revert` PRs merge). The culprit search runs and the
   suspect PR owners plus the pipeline owner are notified. An ADO Task is opened for the incident.
2. Check the incident on the staging dashboard ([dashboard.md](dashboard.md)): culprits, suspects, failing tests and the run link.
3. If the culprit owner lands a fix (`staging-fix` label, `Fixes-staging-break: <incident>` in the body) before
   the next run, the next green run resolves the incident and unfreezes intake.
4. **Failure 2.** The revert is proposed. Approve it with `/approve-revert <incident> <reason>`. The Gatekeeper
   opens `revert/<incident>`, validates it with `mode=verify-branch` and merges when green.
5. **Failure 3.** The pipeline stalls (scheduled runs are skipped). Fix, revert or roll back, then `/staging resume <reason>`.

## Validation failed (infra)

Pool, Helix, artifacts, feeds, timeouts or cancellations. You are notified; there is no immediate retry, no
culprit search and no freeze. Fix or escalate the infrastructure problem. Infra failures still count toward the
3-in-a-row stall. Use `/staging run-now <reason>` once the infrastructure is healthy.

## No culprit confirmed

The culprit is the latest pass → fail transition before head (head counts as failing): a commit that fails while its
parent passes, and every later commit up to head has a probe result (an unprobed later commit could be a fix that moves
the transition). A failure that a later commit in the window already reverted or fixed is listed as
`earlierFailures`, not blamed. No culprit is confirmed when no single commit reproduces (for example, the parent is
unbuildable). The LKG is the first commit's parent: until its probe passes, that commit is not confirmed, and the
verdict's `lkgResult` says why (`unbuildable`, `different-failure`, `not-run`). `probe-record` prints the next commit
to probe while the search continues (queue `WinUI-Staging-Culprit` again). A sync merge from main is never confirmed as the culprit (`syncCulprit` in the
verdict) and `revert-execute` refuses to revert one: reverting it keeps main's ancestry, so the next sync would not
bring the content back. Fix the break on main or with a staging fix PR. Either name a culprit on the incident and use
`/approve-revert`, or roll back the whole unvalidated tail with `/staging rollback <reason>`.

## Override an agent review

`/agent-review override [primary|verifier] <reason>` on the PR sets the check to success for the current head.
Use only when the finding is demonstrably wrong; record the evidence in the reason. For a disputed blocker
use `/agent-review resolve confirm|refute <reason>`.

## Promotion PR

The promotion PR is cut on weekdays at 08:00 IST from the newest promotable LKG (skipped while frozen or without a new
LKG); only review fixes accepted with `/promotion amend` ([below](#amend-a-promotion-pr)) and the monitor's own refresh
with `main` are pushed to it.

- **Manifest:** the PR lists exactly the staging PRs it promotes: the first-parent commits after the LKG of the last
  merged promotion (falling back to the merge base with `main` when that LKG is not an ancestor, e.g. before the first
  promotion), without sync merges (main's own PRs), ejected PRs, or PRs reverted later in the same window (a revert
  is dropped with them when everything it reverts was reverted in the window). A revert reverts only what it names
  explicitly: the commits in its `This reverts commit <sha>` lines, the `#A, #B` list of a pipeline revert
  (`Revert #A, #B (staging-break)`), or the original PR of a GitHub revert (`Revert "Title (#N)"`), never a PR its
  title merely mentions. Reverts apply newest first, so a revert that is itself reverted later in the window cancels out with its own revert and the original PR stays listed (and counts as ejected again if it was ejected). It is not bounded by `git merge-base`:
  after a sync and a true-merged promotion, `main` and staging have several merge bases and the older one would list
  already promoted PRs again.
- **Title:** `[Agent batch] <date>: <areas by PR count> - <N PRs>` (for example `[Agent batch] 2026-12-30: XAML
  Compiler (4), TreeView (1) +1 more area - 6 PRs, 1 revert`), with area names from `.github/area-owners.yml` and
  files no area owns counted as *Other*; a single-PR batch uses that PR's title.
- **Reviewers and authors:** the authors of each promoted PR (its `PR-Owner:` trailer and the staging PR's GitHub
  author, without bots or the automation's account) are requested as reviewers first (at most 10), then the area
  experts. Each promoted PR gets a comment that @mentions its authors with a link to the promotion PR, so GitHub
  emails them. Approvals from these authors do not count toward the 2 required approvals; the monitor's status
  comment lists them as not counted.
- **Branch:** `promote/<ts>` is a merge commit with first parent the LKG and second parent the current `main` head
  ("Merge main into promotion of <tag>"), pushed by the cut. The PR's *Files changed* is then exactly what the batch
  adds to `main`; GitHub does not replay main's own PRs or report false conflicts from an older merge base. The
  promotion records `lkgSha` (the LKG) and `expectedHeadSha` (the merge commit). When `main` is already an ancestor
  of the LKG the branch is the LKG itself.
- **Nothing to promote:** if merging the LKG into `main` changes nothing (only syncs since the last promotion), the cut
  is skipped with `nothing to promote: <tag> adds no changes to main` and that LKG is marked not promotable, so no
  empty promotion PR is opened. `validation-finish` already records such LKGs as not promotable
  (`sync-only: no changes beyond main`); they still move the LKG pointer used for validation windows and culprit
  search.
- **Conflicts with main:** if merging `main` into the LKG conflicts, the branch is the LKG itself and the PR is opened
  as a **draft** with a *Conflicts with main* section listing the conflicting files. The monitor never merges a draft.
  A pipeline owner merges `main` into the branch, resolves and pushes (no force push), comments
  `/promotion amend <reason>` and marks the PR ready for review.
- **Refresh with main:** when GitHub reports an open promotion PR conflicting (`mergeable: false`, e.g. after `main`
  moved), the monitor merges the current `main` head into `promote/<ts>` and pushes it as a fast-forward (one refresh
  per poll). The refresh is recorded as an automatic amendment (actor `promotion-monitor`, reason
  `refresh with main`): earlier approvals and runs no longer count. If that merge conflicts, the pipeline owners get a
  high-severity notification with the conflicting files and the monitor stops refreshing that PR until an owner
  resolves it and runs `/promotion amend <reason>`.

The Promotion Monitor comments `/azp run` to start `WinUI-GitHub-PR` for each new merge candidate (again after `main` moves,
retrying every 30 min up to 3 times before notifying the pipeline owner), takes no run-based action until GitHub
reports a merge candidate, and drops a merge, rerun or failure action if the candidate changed before it executes. It
reruns failed test jobs of the current candidate's run (3 attempts), keeps a pinned status comment, reminds reviewers at 8 h and
escalates at 24 h, and merges it once checks, a completed successful `WinUI-GitHub-PR` run of the current merge
candidate (`refs/pull/N/merge` at the PR's merge commit) and 2 area-expert approvals are in: a true merge of the approved head SHA, which only the pipeline
identity may do (pull-request-only bypass); everyone else's PRs into `main` stay squash-only. Because the bypass also
skips main's ruleset, the monitor enforces two of its rules itself and explains in the status comment what is missing:
every review thread on the PR is resolved (read through GraphQL; if they can't be read it does not merge), and every
check in `promotionRequiredChecks` (`.github/agent-staging/pipeline-owners.json`, e.g. `license/cla` and
`WinUI-GitHub-PR (OneBranch)`) is present and successful on the head. It never merges a draft PR.

- Batch-caused failure: the PR is closed, the LKGs from it on are marked not promotable and a re-cut happens the
  same day after the fix or revert lands in staging. The ADO task and notifications drive the investigation (the
  culprit pipeline only searches staging incidents).
- Pre-existing on main: labeled `blocked-by-main`, re-queued when main is green.
- 3 failed attempts pause promotion until `/promotion resume <reason>`.
- `/eject <pr> <reason>` drops a PR of the open batch: it closes the promotion PR, marks every LKG containing the
  PR not promotable and re-cuts; no later cut includes the PR until it is reverted on staging. `/reject <reason>`
  closes the promotion PR without blaming a PR.
- Any other push to the `promote/*` branch stops monitoring (high-severity `unexpected-head` notification) until a
  pipeline owner accepts it with `/promotion amend <reason>` or closes the PR with `/reject <reason>`.
- **Merge method:** the PR description and the status comment both lead with the warning: merge only with
  "Create a merge commit" (the monitor merges it automatically once approved and green); never squash or rebase. When
  the monitor finds the PR merged it reads the merge commit: fewer than 2 parents is recorded on the promotion
  (`mergedAs: squash`) and sends a high-severity notification to the pipeline owners, who then follow
  [Reconnect staging after a squash-merged promotion](#reconnect-staging-after-a-squash-merged-promotion). A merge
  commit it can't read is recorded as `mergedAs: unknown` with the same notification asking them to check.

## Amend a promotion PR

**When:** a reviewer asks for a fix on the promotion PR itself. Fixing it there lands the fix in `main` with the batch;
`WinUI-Staging-SyncMain` then brings it back to staging.

1. A pipeline owner pushes the fix commits to the PR's `promote/*` branch, on top of its current head (no rebase or
   force push: the cut LKG must stay an ancestor of the head). For a draft opened with *Conflicts with main* (or after
   the monitor reported a refresh conflict), the fix is a merge of `main` into the branch with the conflicts resolved;
   mark the PR ready for review after step 2.
2. Comment `/promotion amend <reason>` on the promotion PR. Within about 10 minutes `process-requests` accepts the new
   head only if the PR is open, targets `main` from its `promote/*` branch and the cut LKG is an ancestor of the head
   (GitHub compare: ahead or identical, 0 behind); otherwise the request fails with the reason. Accepting it records the
   amendment (commits since the previously accepted head, authors, reason, actor) on the promotion, lists it in the
   monitor's status comment and in an *Amendments* section of the PR description, writes the audit log, resumes
   monitoring if the push had stopped it and re-enables the monitor's refresh with `main`. The monitor's own refreshes
   appear in the same list as amendments by `promotion-monitor` ("refresh with main") and reset approvals the same way.
3. Re-run `WinUI-GitHub-PR` with `/azp run` (the monitor also requests it for the new merge candidate). Only a run that
   completes after the amendment counts.
4. Get 2 fresh approvals: approvals submitted before the amendment no longer count (the status comment shows
   "Approvals after amendment N: x/2"), and the reminder and escalation clocks restart.

After the merge, the daily sync merges `main` into staging with the amendment. Expect a sync conflict PR (`sync/main-*`)
if staging changed the same lines since the cut. An amendment that breaks staging arrives in a sync merge, which is
never confirmed as a culprit: fix forward with a `staging-fix` PR or `/staging rollback <reason>`.

## Reconnect staging after a squash-merged promotion

**Why:** a promotion PR squash- or rebase-merged into `main` (instead of "Create a merge commit") adds staging's content
to `main` as a new commit that is not connected to staging's history. Every later `WinUI-Staging-SyncMain` run then
conflicts (add/add on every staging-infrastructure file) and opens a `sync/main-*` conflict PR, and nothing new reaches
staging from `main`. The Promotion Monitor detects it (`mergedAs: squash` on the promotion, high-severity notification).

A pipeline owner reconnects staging with one merge of `main` that takes main's staging infrastructure:

```powershell
git fetch origin main staging/agentic_signoff
git checkout -B reconnect/staging origin/staging/agentic_signoff
git merge --no-ff --no-commit origin/main      # conflicts are expected
# Take main's version of the staging infrastructure (resolves the add/add conflicts) and drop files main deleted there.
$infra = "build/AgentStaging", "docs/agent-staging", ".github/agent-staging", ".github/workflows/staging-*.yml"
git rm -r -q -f --ignore-unmatch -- $infra
git checkout origin/main -- $infra
# Resolve any remaining (product) conflicts by hand, then confirm none are left:
git diff --name-only --diff-filter=U
```

Verify before committing:

1. `git diff --stat origin/main -- $infra` prints nothing: the staging infrastructure equals main's.
2. `git diff --name-only origin/main` lists only staging's own product changes not yet in `main`: every file in it is
   also in `git diff --name-only <promoted-lkg-sha> origin/staging/agentic_signoff` (changes merged into staging after
   the LKG that was promoted).

Then commit and push as a fast-forward of staging (never a force push):

```powershell
git commit -m "Merge main into staging/agentic_signoff (reconnect after squash-merged promotion #<pr>)"
git rev-parse HEAD^1                                               # must print staging's head, not main's
git merge-base --is-ancestor origin/staging/agentic_signoff HEAD   # must succeed: fast-forward of staging
git merge-base --is-ancestor origin/main HEAD                      # must succeed: main is connected again
git push origin HEAD:refs/heads/staging/agentic_signoff
```

Make the merge from staging's side, as above, so its **first parent is staging**. The validation planner walks staging's
first-parent history from the LKG; a merge made from main's side (first parent `main`) makes it treat every `main`
commit since the LKG as a new staging commit, select their change tests and fail the run. If that happened, push a
fast-forward that restores the order without changing the tree, with the staging tip from before the reconnect (not the
LKG, which can be older) as the first parent:
`git commit-tree "<merge>^{tree}" -p <pre-reconnect staging tip> -p <merge> -m "Merge main into staging/agentic_signoff (re-parent)"`.

If the staging ruleset blocks the push, use [Ruleset break-glass](#ruleset-break-glass). Afterwards:

- Close the stale `sync/main-*` conflict PRs and delete their branches; the next sync is clean.
- If a promotion PR is open that was cut from an LKG older than the reconnect, close it on GitHub (not `/reject`, which
  re-cuts from the newest LKG, which is still pre-reconnect) and run `/staging run-now <reason>`. The next green run
  creates an LKG that contains the reconnect, and the next cut promotes from it.

## Kill switch

`/staging kill-switch on <reason>` (any `@microsoft/tm-winui` member) stops intake (the intake check fails every
PR) and staging automation, including the promotion cut, the Promotion Monitor and the main sync (operator commands
still run). Only the accountable owner can turn it off with `/staging kill-switch off <reason>`.

## LKG

- `/lkg invalidate <tag> <reason>` marks an LKG as unusable (never deleted) and moves `staging-lkg/latest` back to
  the newest valid LKG.
- LKG older than 8 h pages the pipeline owner; older than 24 h pauses intake.
- Agents start work from the LKG: `build/AgentStaging/scripts/Get-StagingLkg.ps1 -Checkout`.

## Ruleset break-glass

Rulesets are applied only by a tm-winui JIT admin. To bypass in an emergency, temporarily add a bypass actor
to the staging ruleset, perform the action, remove the bypass, and record it with an audit comment
(`/staging freeze` with the reason) so it appears in the audit log. Never change the `main` rulesets for staging.

## Flaky BVT test

Flaky tests are removed from the BVT, never fixed or skipped in test code as part of staging work.

1. The weekly admission job (`python -m agentstaging bvt-admission`) lists tests to demote, or a pipeline owner
   identifies one from a staging failure classified as flaky.
2. Quarantine it in the manifest only:
   `python -m agentstaging bvt-quarantine --test <full test name> --reason "<evidence>"`
   (or `--from-admission <admission.json>` for the weekly list), and open a PR with the manifest change.
3. The validation plan turns the quarantine into the BVT query (`(@BVT='True') AND NOT (@Name=...)`), so the test
   stops running in the BVT from the next run. Its `BVT=True` property stays in the source.
4. To bring a test back, `bvt-quarantine --release --test <name>` once it is stable again (admission rules).

## Restore the state store

With an `adogit://` store, every state is a commit on the state branch of the private state repository (nothing is
pruned). To inspect it or undo a bad write, turn the kill switch on, then clone the state repository (URL from
`AgentStagingStore`; needs Contribute on it):

```powershell
git clone --branch state https://dev.azure.com/<organization>/<project>/_git/<state-repository> state
cd state
git log --oneline                          # one commit per write: "replace state/pipeline", "create audit/...", ...
git show HEAD:state/pipeline.json          # current record; <commit>:<path> for an older one
# Restore the whole store to <good> as a new commit on top of the tip (no force push, history is kept):
$restore = git commit-tree "<good>^{tree}" -p HEAD -m "restore state to <good>"
git push origin "${restore}:refs/heads/state"
```

To restore one record, `git checkout <good> -- <table>/<key>.json`, commit and push. A push that races a pipeline
write is rejected; pull and retry. Then turn the kill switch off.

## Merge queue

Every 10 minutes the monitor pipeline runs `python -m agentstaging merge-queue`. It squash-merges at most one green
agent PR per pass (all of `review.requiredChecks` in
`agent-review-policy.json`: `license/cla`, `Validate area owners`, `staging-intake-policy`,
`winui-agent-review/primary`, `winui-agent-review/verifier`, `staging-human-signoff`), in `Depends-On: #N` order, bound to the reviewed head
SHA. PRs that are behind staging get their branch updated. While intake is frozen only `staging-fix`/`revert` PRs
merge; the kill switch stops all merges; `intake.maxMergesPerDay` caps the day. Agent and human PRs are treated
the same: no human review at staging. Main sync conflict PRs (`sync/main-*`) are never merged by the queue: a
pipeline owner merges them with a merge commit. Generated revert PRs (`revert/<incident>`) also need a
`staging-verify-branch` success on their current head; if the queue updates a behind revert branch, queue
WinUI-Staging-Validation with `mode=verify-branch` on it again.
