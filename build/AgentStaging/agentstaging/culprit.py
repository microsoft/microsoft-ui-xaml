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


def _effective(commits, results):
    """Probe results plus the head: the failed validation run already showed it failing (unless a probe says else)."""
    if commits and commits[-1].sha not in results:
        return dict(results, **{commits[-1].sha: FAIL})
    return results


def _bounds(commits, results):
    """(index of the latest pass or -1 for the LKG, index of the first failure after it or None).

    Head fails, so the culprit is the latest pass -> fail transition. A failure that an earlier commit in the window
    already reverted or fixed sits before a later pass and is not what head fails on.
    """
    good = next((i for i in range(len(commits) - 1, -1, -1) if results.get(commits[i].sha) == PASS), -1)
    bad = next((i for i in range(good + 1, len(commits)) if results.get(commits[i].sha) == FAIL), None)
    return good, bad


def unprobed_after(window, results, index):
    """Commits after `index` (excluding head) without a probe result, newest first: any of them could be a later pass
    (a fix) that moves the latest pass -> fail transition."""
    commits = _commits(window)
    return [commits[i].sha for i in range(len(commits) - 2, index, -1) if commits[i].sha not in results]


def next_bisect(window, results):
    """Next sha to test, or None when the search can't narrow further."""
    commits = _commits(window)
    if not commits:
        return None
    results = _effective(commits, results)
    good, bad = _bounds(commits, results)
    if bad is None:
        return None
    untested = [i for i in range(good + 1, bad) if commits[i].sha not in results]
    if untested:
        return commits[untested[len(untested) // 2]].sha
    later = unprobed_after(commits, results, bad)
    return later[0] if later else None


def confirm(results, window):
    """Confirmed only when the culprit fails, its parent passes and every later commit up to head has a result."""
    commits = _commits(window)
    evidence = [{"sha": c.sha, "pr": c.pr, "result": results[c.sha]} for c in commits if c.sha in results]
    results = _effective(commits, results)
    good, bad = _bounds(commits, results)
    # Failures before the latest pass were reverted or fixed inside the window; reported, not blamed.
    earlier = [c.pr for c in commits[:max(good, 0)] if results.get(c.sha) == FAIL]
    outcome = {"status": "unconfirmed", "culprits": [], "suspects": [], "evidence": evidence,
               "earlierFailures": earlier}
    if bad is None:
        return outcome
    parent_passes = bad == 0 or results.get(commits[bad - 1].sha) == PASS
    if parent_passes and not unprobed_after(commits, results, bad) and commits[bad].kind == "sync":
        # A sync merge is not revertible: the revert keeps main's ancestry, so the next sync would not bring the
        # content back and a later merge could drop main changes. A human fixes it on main or staging.
        outcome["syncCulprit"] = commits[bad].sha
    elif parent_passes and not unprobed_after(commits, results, bad):
        outcome["status"] = "confirmed"
        outcome["culprits"] = [commits[bad].pr]
        outcome["suspects"] = [commits[bad].pr]
    else:
        outcome["suspects"] = [c.pr for c in commits[good + 1:bad + 1] if c.kind != "sync"]
    return outcome