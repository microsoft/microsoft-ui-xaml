"""Culprit search over a staging window (WI-44, spec §6 step 3).

`window` is the list of staging commits after the LKG (exclusive) up to head, oldest first.
The LKG is assumed to pass and is the implicit parent of `window[0]`. Probe results map
sha -> "pass" | "fail" | "unbuildable".
"""

from .models import StagingCommit

PASS = "pass"
FAIL = "fail"
UNBUILDABLE = "unbuildable"


def _commits(window):
    return [c if isinstance(c, StagingCommit) else StagingCommit.from_dict(c) for c in window]


def probe_plan(window, ranked):
    """PR numbers to probe (commit vs. parent): agent-ranked suspects first, then the rest."""
    prs = [c.pr for c in _commits(window) if c.kind != "sync"]
    plan = []
    for pr in list(ranked) + prs:
        if pr in prs and pr not in plan:
            plan.append(pr)
    return plan


def _bounds(commits, results):
    """(index of the latest pass or -1 for the LKG, index of the first failure after it or None).

    Head fails, so the culprit is the latest pass -> fail transition. A failure that an earlier commit in the window
    already reverted or fixed sits before a later pass and is not what head fails on.
    """
    good = next((i for i in range(len(commits) - 1, -1, -1) if results.get(commits[i].sha) == PASS), -1)
    bad = next((i for i in range(good + 1, len(commits)) if results.get(commits[i].sha) == FAIL), None)
    return good, bad


def next_bisect(window, results):
    """Next sha to test, or None when the search can't narrow further."""
    commits = _commits(window)
    if not commits:
        return None
    good, bad = _bounds(commits, results)
    if bad is None:
        head = commits[-1].sha
        return head if head not in results else None
    untested = [i for i in range(good + 1, bad) if commits[i].sha not in results]
    if not untested:
        return None
    return commits[untested[len(untested) // 2]].sha


def confirm(results, window):
    commits = _commits(window)
    evidence = [{"sha": c.sha, "pr": c.pr, "result": results[c.sha]} for c in commits if c.sha in results]
    good, bad = _bounds(commits, results)
    # Failures before the latest pass were reverted or fixed inside the window; reported, not blamed.
    earlier = [c.pr for c in commits[:max(good, 0)] if results.get(c.sha) == FAIL]
    outcome = {"status": "unconfirmed", "culprits": [], "suspects": [], "evidence": evidence,
               "earlierFailures": earlier}
    if bad is None:
        return outcome
    parent_passes = bad == 0 or results.get(commits[bad - 1].sha) == PASS
    if parent_passes:
        outcome["status"] = "confirmed"
        outcome["culprits"] = [commits[bad].pr]
        outcome["suspects"] = [commits[bad].pr]
    else:
        outcome["suspects"] = [c.pr for c in commits[good + 1:bad + 1] if c.kind != "sync"]
    return outcome
