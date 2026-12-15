"""BVT admission, provisional admission and demotion per architecture (WI-30, spec §5.1)."""

from datetime import datetime

from .models import utc_iso

FULL_RUNS = 200
FULL_PASS_RATE = 0.995
PROVISIONAL_RUNS = 30


def _is_frozen(test: str, arch: str, frozen) -> bool:
    return test in frozen or f"{test}@{arch}" in frozen


def evaluate(test_stats: dict, frozen, now: datetime) -> dict:
    """test_stats: {test: {arch: {runs, failures, lastFailureOnLkg}}}. Counts are after retries.

    frozen: tests linked to open staging-break incidents (`test` or `test@arch`); never demoted.
    """
    frozen = set(frozen or ())
    result = {"admit": [], "provisional": [], "demote": [], "keep": [], "evaluatedAt": utc_iso(now)}
    for test in sorted(test_stats):
        for arch in sorted(test_stats[test]):
            stats = test_stats[test][arch] or {}
            runs = int(stats.get("runs", 0))
            failures = int(stats.get("failures", 0))
            rate = (runs - failures) / runs if runs else 0.0
            entry = {"test": test, "arch": arch, "runs": runs, "failures": failures,
                     "passRate": round(rate, 5)}
            if runs >= FULL_RUNS and rate >= FULL_PASS_RATE:
                bucket, reason = "admit", f"{rate:.2%} over {runs} runs"
            elif runs >= PROVISIONAL_RUNS and failures == 0:
                bucket, reason = "provisional", f"0 failures over {runs} runs"
            elif failures and rate < FULL_PASS_RATE:
                if _is_frozen(test, arch, frozen):
                    bucket, reason = "keep", "linked to an open incident (frozen)"
                elif stats.get("lastFailureOnLkg"):
                    bucket, reason = "demote", f"{rate:.2%} over {runs} runs; fails on LKG (baseline flaky)"
                else:
                    bucket, reason = "keep", "below threshold without baseline-flakiness evidence"
            else:
                bucket, reason = "keep", f"insufficient history ({runs} runs)"
            entry["reason"] = reason
            result[bucket].append(entry)
    return result


BVT_BASE_QUERY = "@BVT='True'"


def _name_pattern(name: str) -> str:
    """TAEF @Name wildcard for a manifest test name: '*Class::Method' (native) or '*Class.Method' (managed)."""
    sep = "::" if "::" in name else "."
    parts = [p for p in name.split(sep) if p]
    if len(parts) < 2:
        raise ValueError(f"not a fully qualified test name: {name}")
    if "'" in name or '"' in name:
        raise ValueError(f"test name must not contain quotes: {name}")
    return "*" + sep.join(parts[-2:])


def bvt_query(manifest: dict) -> str:
    """TAEF query for the BVT: every BVT=True test except quarantined (flaky) ones.

    Flaky BVT tests are removed from the BVT through the manifest only; test sources are not edited.
    """
    names = sorted({q["name"] for q in manifest.get("quarantine") or []})
    if not names:
        return BVT_BASE_QUERY
    excluded = " OR ".join(f"@Name='{_name_pattern(n)}'" for n in names)
    return f"({BVT_BASE_QUERY}) AND NOT ({excluded})"


def quarantine(manifest: dict, names, reason: str, since: str) -> tuple:
    """Add tests to the manifest quarantine. Returns (manifest, added names). Unknown names raise ValueError."""
    known = {t["name"] for t in manifest.get("tests", [])}
    current = {q["name"] for q in manifest.get("quarantine") or []}
    added = []
    for name in names:
        if name not in known:
            raise ValueError(f"{name} is not in the BVT manifest")
        if name not in current:
            manifest.setdefault("quarantine", []).append({"name": name, "reason": reason, "since": since})
            added.append(name)
    manifest.get("quarantine", []).sort(key=lambda q: q["name"])
    return manifest, added


def release(manifest: dict, names) -> tuple:
    before = manifest.get("quarantine") or []
    keep = [q for q in before if q["name"] not in set(names)]
    manifest["quarantine"] = keep
    return manifest, sorted({q["name"] for q in before} - {q["name"] for q in keep})
