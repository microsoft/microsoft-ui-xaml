"""Last-known-good (LKG) build lifecycle (WI-38, WI-38a, spec §15, proposal §6A)."""

from datetime import datetime, timedelta, timezone

from . import ARCHITECTURES, LKG_TAG_PREFIX, TEST_ARCHITECTURES
from .models import RESULT_PASS, LkgRecord, ValidationRun, parse_iso, utc_iso

CHANGE_TESTS_OK = ("pass", "none", "skipped-no-selectors")
PAGE_AFTER = timedelta(hours=8)
PAUSE_AFTER = timedelta(hours=24)
ALERT_PAGE_PIPELINE_OWNER = "page-pipeline-owner"
ALERT_PAUSE_INTAKE = "pause-intake"


def _as_run(run) -> ValidationRun:
    return run if isinstance(run, ValidationRun) else ValidationRun.from_dict(run)


def _as_record(record) -> LkgRecord:
    return record if isinstance(record, LkgRecord) else LkgRecord.from_dict(record)


def _as_time(value):
    if not value:
        return None
    return value if isinstance(value, datetime) else parse_iso(value)


def qualifies(run: ValidationRun):
    """(ok, reasons). LKG needs a pass with the build green on every arch and BVT and change tests green on the
    tested arches (arm64 is build-only); change tests failing only as the LKG already does (known LKG failures)
    still qualify."""
    run = _as_run(run)
    reasons = []
    if run.result != RESULT_PASS:
        reasons.append(f"run result is {run.result or 'missing'}")
    if not run.sha:
        reasons.append("run has no sha")
    for arch in ARCHITECTURES:
        leg = run.legs.get(arch)
        if not leg:
            reasons.append(f"{arch}: leg missing")
            continue
        if leg.get("build") != "pass":
            reasons.append(f"{arch}: build is {leg.get('build') or 'missing'}")
        if arch not in TEST_ARCHITECTURES:
            continue
        if leg.get("bvt") != "pass":
            reasons.append(f"{arch}: bvt is {leg.get('bvt') or 'missing'}")
        if leg.get("changeTests") not in CHANGE_TESTS_OK and not (run.knownFailures and not run.failures):
            reasons.append(f"{arch}: changeTests is {leg.get('changeTests') or 'missing'}")
    return not reasons, reasons


def tag_name(now: datetime) -> str:
    return LKG_TAG_PREFIX + now.astimezone(timezone.utc).strftime("%Y%m%d-%H%M")


def make_record(run: ValidationRun, now: datetime) -> LkgRecord:
    run = _as_run(run)
    return LkgRecord(
        sha=run.sha,
        tag=tag_name(now),
        runId=run.runId,
        createdAt=utc_iso(now),
        prs=[c["pr"] for c in run.window if isinstance(c, dict) and "pr" in c],
        artifacts={arch: (run.legs.get(arch) or {}).get("artifact", f"{run.runId}/{arch}")
                   for arch in ARCHITECTURES},
    )


def _newest_first(records):
    return sorted(map(_as_record, records), key=lambda r: (r.createdAt, r.tag), reverse=True)


def latest_promotable(records):
    for record in _newest_first(records):
        if not record.invalidated and record.promotable:
            return record
    return None


def invalidate(record: LkgRecord, reason: str) -> LkgRecord:
    """Return an invalidated copy; records are never deleted. The first reason is kept."""
    record = _as_record(record)
    data = record.to_dict()
    if not record.invalidated:
        data.update(invalidated=True, invalidatedReason=reason)
    return LkgRecord.from_dict(data)


def age_alerts(lkg_at, now: datetime) -> list:
    at = _as_time(lkg_at)
    if at is None:
        return []
    age = now - at
    alerts = []
    if age > PAGE_AFTER:
        alerts.append(ALERT_PAGE_PIPELINE_OWNER)
    if age > PAUSE_AFTER:
        alerts.append(ALERT_PAUSE_INTAKE)
    return alerts


def retention(records, now: datetime, keep_days: int = 14, protected=None) -> list:
    """Tags whose artifacts can be released: older than keep_days, not the latest
    promotable LKG and not referenced by an open incident or promotion (`protected`)."""
    protected = set(protected or ())
    latest = latest_promotable(records)
    cutoff = now - timedelta(days=keep_days)
    out = []
    for record in _newest_first(records):
        if latest is not None and record.tag == latest.tag:
            continue
        if record.tag in protected or record.sha in protected:
            continue
        if parse_iso(record.createdAt) < cutoff:
            out.append(record.tag)
    return sorted(out)
