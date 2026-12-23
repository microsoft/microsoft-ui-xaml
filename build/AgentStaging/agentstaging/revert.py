"""Revert and rollback planning (WI-47, WI-48, spec §6 steps 6 and 6a).

`window` is oldest first. Plans list PRs newest first so each revert applies cleanly.
"""

from .models import StagingCommit


def _commits(window):
    return [c if isinstance(c, StagingCommit) else StagingCommit.from_dict(c) for c in window]


def dependents(window, culprits):
    """Later PRs that share files with, or declare Depends-On, a culprit or another dependent."""
    culprits = set(culprits)
    implicated = []
    found = []
    for c in _commits(window):
        if c.pr in culprits:
            implicated.append(c)
            continue
        if c.kind == "sync" or not implicated:
            continue
        files = set(c.files)
        deps = set(c.dependsOn)
        if any(files & set(p.files) or p.pr in deps for p in implicated):
            implicated.append(c)
            found.append(c.pr)
    return list(reversed(found))


def plan_revert(window, culprits):
    commits = _commits(window)
    culprits = set(culprits)
    missing = culprits - {c.pr for c in commits}
    if missing:
        raise ValueError(f"culprits not in window: {sorted(missing)}")
    syncs = [c.sha for c in commits if c.pr in culprits and c.kind == "sync"]
    if syncs:
        # Reverting a sync merge keeps main's ancestry: the next sync would not restore its content.
        raise ValueError(f"sync merges cannot be reverted as culprits: {syncs}")
    deps = set(dependents(commits, culprits))
    chosen = [c for c in reversed(commits) if c.pr in culprits or c.pr in deps]
    prs = [c.pr for c in chosen]
    reason = "Culprit " + ", ".join(f"#{p}" for p in sorted(culprits))
    if deps:
        reason += "; dependents " + ", ".join(f"#{p}" for p in prs if p in deps) + " (shared files or Depends-On)"
    return {
        "revert": prs,
        "shas": [c.sha for c in chosen],
        "culprits": sorted(culprits),
        "dependents": [p for p in prs if p in deps],
        "reason": reason,
        "requiresBuildValidation": True,
        "title": "Revert " + ", ".join(f"#{p}" for p in prs) + " (staging-break)",
    }


def plan_rollback(window, lkg_sha):
    """Revert the whole unvalidated tail after the LKG. Sync merges are reverted with `-m 1`."""
    commits = _commits(window)
    shas = [c.sha for c in commits]
    tail = commits[shas.index(lkg_sha) + 1:] if lkg_sha in shas else commits
    tail = list(reversed(tail))
    return {
        "revert": [c.pr for c in tail if c.kind != "sync"],
        "shas": [c.sha for c in tail],
        "mergeReverts": [{"sha": c.sha, "pr": c.pr, "mainline": 1} for c in tail if c.kind == "sync"],
        "lkgSha": lkg_sha,
        "reason": f"Roll back staging to LKG {lkg_sha}: revert {len(tail)} commit(s) after it",
        "requiresBuildValidation": True,
        "title": f"Roll back staging to LKG {lkg_sha[:10]} (staging-break)",
    }
