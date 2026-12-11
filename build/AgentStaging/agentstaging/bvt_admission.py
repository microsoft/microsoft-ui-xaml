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
