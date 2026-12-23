"""Dependency-ordered auto-merge into staging (WI-21) and the head-SHA-verified merge it issues (WI-53).

Runs every 10 minutes from WinUI-Staging-PromotionMonitor. The staging ruleset requires PRs to be up to date with
staging, so at most one PR is merged per pass; PRs that are behind get their branch updated and are reconsidered
on the next pass after their checks re-run.
"""

import re

from . import STAGING_BRANCH

AGENT_LABEL = "agent-authored"
FIX_LABELS = {"staging-fix", "revert"}
DEFAULT_REQUIRED_CHECKS = ["license/cla", "Validate area owners", "staging-intake-policy",
                           "winui-agent-review/primary", "winui-agent-review/verifier"]
DEPENDS_RE = re.compile(r"^Depends-On:\s*(.+)$", re.IGNORECASE | re.MULTILINE)
# sync-main conflict PRs must land with a merge commit to keep main's ancestry; a pipeline owner merges them.
SYNC_BRANCH_PREFIX = "sync/main-"
# Generated revert PRs (revert/<incident>) merge only once WinUI-Staging-Validation mode=verify-branch passed on the head.
REVERT_BRANCH_PREFIX = "revert/"
VERIFY_BRANCH_CHECK = "staging-verify-branch"


def depends_on(body: str) -> list:
    out = []
    for match in DEPENDS_RE.finditer(body or ""):
        out += [int(n) for n in re.findall(r"#(\d+)", match.group(1))]
    return sorted(set(out))


def _order(prs):
    """Dependencies first, then oldest PR number; cycles fall back to PR number."""
    by_number = {p["number"]: p for p in prs}
    ordered, visiting, done = [], set(), set()

    def visit(number):
        if number in done or number not in by_number:
            return
        if number in visiting:
            return
        visiting.add(number)
        for dep in depends_on(by_number[number].get("body", "")):
            visit(dep)
        visiting.discard(number)
        done.add(number)
        ordered.append(by_number[number])

    for number in sorted(by_number):
        visit(number)
    return ordered


def plan_merges(prs, state, policy, merged_numbers, closed_unmerged, merged_today):
    """Return (actions, decisions). `prs` are open PRs into staging:
    {number, labels, body, headSha, headRef, draft, baseRef, mergeableState, checks: {name: conclusion}}.
    `merged_numbers`/`closed_unmerged` hold PR numbers known to be merged / closed without merging."""
    decisions, actions = [], []
    if state.killSwitch:
        return [], [("*", "kill switch is on")]
    required = (policy.get("review") or {}).get("requiredChecks") or DEFAULT_REQUIRED_CHECKS
    cap = int((policy.get("intake") or {}).get("maxMergesPerDay", 0) or 0)
    budget = (cap - merged_today) if cap else 1
    merged_this_pass = False
    open_numbers = {p["number"] for p in prs}

    for pr in _order(prs):
        number = pr["number"]
        labels = {l.lower() for l in pr.get("labels") or []}
        if pr.get("draft") or pr.get("baseRef") != STAGING_BRANCH:
            decisions.append((number, "draft or not targeting staging"))
            continue
        head_ref = pr.get("headRef") or ""
        if head_ref.startswith(SYNC_BRANCH_PREFIX):
            decisions.append((number, "main sync PR: a pipeline owner merges it with a merge commit (never squash)"))
            continue
        if state.frozen and not labels & FIX_LABELS:
            decisions.append((number, "intake frozen: only staging-fix/revert PRs merge"))
            continue
        deps = depends_on(pr.get("body", ""))
        missing = [d for d in deps if d in closed_unmerged]
        if missing:
            decisions.append((number, "depends on closed, unmerged PR(s) " + ", ".join(f"#{d}" for d in missing)))
            continue
        waiting = [d for d in deps if d not in merged_numbers]
        if waiting:
            where = "open" if any(d in open_numbers for d in waiting) else "not merged"
            decisions.append((number, f"waiting for {where} dependency " + ", ".join(f"#{d}" for d in waiting)))
            continue
        checks = pr.get("checks") or {}
        needed = list(required) + ([VERIFY_BRANCH_CHECK] if head_ref.startswith(REVERT_BRANCH_PREFIX) else [])
        not_green = [c for c in needed if checks.get(c) != "success"]
        if not_green:
            decisions.append((number, "checks not green: " + ", ".join(not_green)))
            continue
        merge_state = pr.get("mergeableState", "")
        if merge_state == "dirty":
            decisions.append((number, "merge conflicts with staging"))
            continue
        if merge_state == "behind":
            actions.append({"type": "update-branch", "pr": number, "sha": pr["headSha"]})
            decisions.append((number, "behind staging: branch update requested"))
            continue
        if merge_state not in ("clean", "unstable", "has_hooks"):
            decisions.append((number, f"not mergeable yet ({merge_state or 'unknown'})"))
            continue
        if merged_this_pass or budget <= 0:
            decisions.append((number, "eligible; waiting for the next pass" if budget > 0 else "daily merge cap reached"))
            continue
        actions.append({"type": "merge", "pr": number, "sha": pr["headSha"], "method": "squash"})
        decisions.append((number, "merge (squash)"))
        merged_this_pass = True
        budget -= 1
    return actions, decisions
