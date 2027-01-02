"""Culprit search over a staging window (WI-44, spec §6 step 3).

`window` is the list of staging commits after the LKG (exclusive) up to head, oldest first.
The LKG is the implicit parent of `window[0]`; it is probed too, and a failing test that fails the same way at
the LKG is pre-existing (main or the environment), never a staging PR's. Probe results map
sha -> "pass" | "fail" | "different-failure" | "unbuildable", derived per test by `classify_probe` and `aggregate`.
"""

from .models import StagingCommit

PASS = "pass"
FAIL = "fail"
DIFFERENT = "different-failure"
UNBUILDABLE = "unbuildable"
NOT_RUN = "not-run"


# The probe runs its tests through `cmd` (RunHelixWorkItem-Staging.cmd), whose command line is limited to 8191
# characters: a long list of explicit names never reaches te.exe ("The input line is too long").
MAX_PROBE_SELECTORS_LENGTH = 3000


def probe_selectors(tests, limit=MAX_PROBE_SELECTORS_LENGTH):
    """TAEF selectors for a probe: the failing tests by name, or one `<class>.*` / `<class>::*` selector per test class
    when the names would make the query too long. Other tests of those classes then run too; a probe only classifies
    the incident's failing tests, so they do not change its result."""
    tests = sorted(set(tests))
    if sum(len(t) + len("@Name='' OR ") for t in tests) <= limit:
        return tests
    out = set()
    for test in tests:
        sep = "::" if "::" in test else "."
        head = test.rpartition(sep)[0]
        out.add(f"{head}{sep}*" if head else test)
    return sorted(out)


def classify_probe(expected, summary):
    """{test: outcome} for the incident's failing tests (`expected`: [{test, signature}]) from a probe's summary.json:
    `fail` when it fails with the same signature, `different-failure` when it fails otherwise, `pass` when it ran
    (`changeTestsRun`) without failing, `not-run` otherwise."""
    summary = summary or {}
    failed = {}
    for leg in (summary.get("legs") or {}).values():
        for f in (leg or {}).get("failures") or []:
            failed.setdefault(f.get("test"), set()).add(f.get("signature") or "")
    ran = set(summary.get("changeTestsRun") or [])
    out = {}
    for f in expected or []:
        test, signature = f["test"], f.get("signature") or ""
        if test in failed:
            out[test] = FAIL if (not signature or signature in failed[test]) else DIFFERENT
        else:
            out[test] = PASS if test in ran else NOT_RUN
    return out


def classify_probe_by_arch(expected, summary):
    """{"test@arch": outcome} like `classify_probe`, but each failure is matched on its own architecture's leg."""
    summary = summary or {}
    legs = summary.get("legs") or {}
    ran = set(summary.get("changeTestsRun") or [])
    out = {}
    for f in expected or []:
        test, arch, signature = f["test"], f.get("arch", ""), f.get("signature") or ""
        leg = legs.get(arch)
        failed = {x.get("signature") or "" for x in ((leg or {}).get("failures") or []) if x.get("test") == test}
        if failed:
            # Pre-existing needs the same failure: an empty signature proves nothing.
            outcome = FAIL if (signature and signature in failed) else DIFFERENT
        else:
            outcome = PASS if leg is not None and test in ran else NOT_RUN
        out[f"{test}@{arch}"] = outcome
    return out


def pre_existing(lkg_outcomes):
    """Failing tests that fail the same way at the LKG: not caused by any commit in the window."""
    return {t for t, o in (lkg_outcomes or {}).items() if o == FAIL}


def aggregate(outcomes, ignore=()):
    """One commit's result from its per-test outcomes, without the `ignore`d (pre-existing) tests: `fail` when any
    test fails as in the run, else `different-failure` when any fails otherwise, `pass` when all ran and passed, and
    None when a test did not run (no result: a pass must have run every test)."""
    left = {t: o for t, o in (outcomes or {}).items() if t not in set(ignore)}
    if not left:
        return None
    values = set(left.values())
    if FAIL in values:
        return FAIL
    if DIFFERENT in values:
        return DIFFERENT
    return PASS if values == {PASS} else None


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


def confirm(results, window, lkg_result=PASS):
    """Confirmed only when the culprit fails, its parent passes and every later commit up to head has a result. The
    LKG is the first commit's parent: `lkg_result` is its probe result without the pre-existing tests (PASS only
    when the run has no LKG to probe); any other result, or none, leaves the first commit unconfirmed."""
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
    # A commit failing for another reason neither passes nor reproduces the run: a human looks at it.
    outcome["differentFailures"] = [c.pr for c in commits[good + 1:bad] if results.get(c.sha) == DIFFERENT]
    parent_passes = (lkg_result == PASS) if bad == 0 else results.get(commits[bad - 1].sha) == PASS
    if bad == 0 and lkg_result != PASS:
        outcome["lkgResult"] = lkg_result or NOT_RUN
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