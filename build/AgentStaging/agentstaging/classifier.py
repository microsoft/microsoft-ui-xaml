"""Run and failure classification (WI-42, spec §6 step 1, §19, §21)."""

import re

from .models import (
    FAILURE_BUILD,
    FAILURE_INFRA,
    FAILURE_TEST,
    TestFailure,
    ValidationRun,
)

REGRESSION = "regression"
BASELINE = "baseline"
INCONCLUSIVE = "inconclusive"
FLAKY = "flaky"

DEFAULT_INFRA_SIGNATURES = [
    r"helix.*(time[d ]?out|timeout|exceeded)",
    r"work ?item.*timed? ?out",
    r"(agent|machine).*(lost|lost communication|disconnected)",
    r"lost communication with the server",
    r"nuget.*(401|403|503|unauthorized|service unavailable)",
    r"(401|503) \(?(unauthorized|service unavailable)",
    r"unable to load the service index",
    r"(artifact|drop).*(download|fetch).*(fail|error)",
    r"failed to download artifact",
    r"no space left on device",
    r"(disk|drive) (is )?full",
    r"there is not enough space on the disk",
    r"the operation was canceled",
]

_GUID = re.compile(r"\{?[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}\}?")
_WIN_PATH = re.compile(r"(?:[A-Za-z]:|\\\\[^\\\s]+)(?:\\[^\\\s:\"'<>|]+)+\\?")
_UNIX_PATH = re.compile(r"(?<![\w.])/(?:[^/\s:\"'<>|]+/)+[^/\s:\"'<>|]*")
_HEX = re.compile(r"\b0x[0-9a-fA-F]+\b")
_NUMBER = re.compile(r"\b\d+(?:\.\d+)*\b")
_SPACE = re.compile(r"\s+")


def normalize_signature(message: str) -> str:
    """Strip run-specific noise (GUIDs, paths, addresses, numbers) from a failure message."""
    text = message or ""
    text = _GUID.sub("<guid>", text)
    text = _WIN_PATH.sub("<path>", text)
    text = _UNIX_PATH.sub("<path>", text)
    text = _HEX.sub("<addr>", text)
    text = _NUMBER.sub("<n>", text)
    return _SPACE.sub(" ", text).strip().lower()


def _as_run(run) -> ValidationRun:
    return run if isinstance(run, ValidationRun) else ValidationRun.from_dict(run)


def _as_failure(item) -> TestFailure:
    return item if isinstance(item, TestFailure) else TestFailure.from_dict(item)


def classify_run(run: ValidationRun, infra_signatures=None) -> str:
    """Return build | test | infra for a failed run. Unclear failures are product (test).

    Test failures are judged row by row: one failure that matches no infra signature is product evidence, even when
    other rows (a canceled test) or another job (a transient service error in one shard) look like infra."""
    run = _as_run(run)
    patterns = [re.compile(p, re.IGNORECASE) for p in (
        DEFAULT_INFRA_SIGNATURES if infra_signatures is None else infra_signatures)]

    def infra_like(message):
        return any(p.search(message or "") for p in patterns)

    messages = [f.get("message", "") if isinstance(f, dict) else f.message for f in run.failures]
    product_failures = [m for m in messages if not infra_like(m)]
    if run.infraReason or run.failureType == FAILURE_INFRA:
        return FAILURE_TEST if product_failures and not run.buildErrors else FAILURE_INFRA
    if any(infra_like(e.get("message", "")) for e in run.buildErrors):
        return FAILURE_INFRA
    if messages and not product_failures:
        return FAILURE_INFRA
    if run.buildErrors or any((leg or {}).get("build") == "fail" for leg in run.legs.values()):
        return FAILURE_BUILD
    return FAILURE_TEST


def _sig(failure: TestFailure) -> str:
    return normalize_signature(failure.signature or failure.message)


_SEVERITY = {REGRESSION: 3, INCONCLUSIVE: 2, BASELINE: 1, FLAKY: 0}


def classify_failures(current, lkg) -> dict:
    """Classify each failing test against the same tests re-run on the LKG build.

    `lkg` holds LKG results (any pass means it passed there, spec §20); a test missing
    from `lkg` could not run on the LKG payload.
    """
    baseline = {}
    for item in map(_as_failure, lkg):
        baseline.setdefault(item.test, []).append(item)
    out = {}
    for failure in map(_as_failure, current):
        if failure.passes > 0:
            verdict = FLAKY
        elif failure.test not in baseline:
            verdict = INCONCLUSIVE
        else:
            candidates = [b for b in baseline[failure.test] if b.arch == failure.arch] or baseline[failure.test]
            failed_same = any(
                b.passes == 0 and _sig(b) == _sig(failure)
                for b in candidates)
            verdict = BASELINE if failed_same else REGRESSION
        previous = out.get(failure.test)
        if previous is None or _SEVERITY[verdict] > _SEVERITY[previous]:
            out[failure.test] = verdict
    return out
