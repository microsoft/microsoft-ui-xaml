"""Reviewer quality and pipeline health metrics (WI-25c, WI-60)."""

from statistics import mean

from .models import RESULT_PASS, parse_iso, utc_iso
from .review import match_findings

BLOCKING = ("P0", "P1")


def _rate(num, den):
    return round(num / den, 4) if den else None


def _findings(run) -> list:
    if not run:
        return []
    run = run if isinstance(run, dict) else run.to_dict()
    return [f if isinstance(f, dict) else f.to_dict() for f in run.get("findings") or []]


def _blockers(findings) -> list:
    return [f for f in findings if f.get("severity") in BLOCKING]


def reviewer_metrics(reviews) -> dict:
    """Rates from [{primary, verifier, outcome: merged|reverted|blocked, escaped}].

    catchRate: bad changes (confirmed blocker, revert or escape) caught by a confirmed blocker before merge.
    refutationRate: primary blockers the verifier did not confirm.
    disputeRate: verified reviews with at least one disputed (primary-only) blocker.
    missRate: blockers found only by the verifier, over all verifier blockers.
    escapeRate: merged or reverted changes that later escaped (or were reverted).
    """
    total = verified = disputed_reviews = 0
    primary_blockers = refuted = verifier_blockers = missed = 0
    bad = caught = landed = escaped = 0
    for r in reviews or []:
        total += 1
        primary, verifier = _findings(r.get("primary")), _findings(r.get("verifier"))
        outcome = r.get("outcome")
        is_escape = bool(r.get("escaped")) or outcome == "reverted"
        confirmed_blocker = False
        if r.get("verifier"):
            verified += 1
            pairs, primary_only, verifier_only = match_findings(primary, verifier)
            confirmed_blocker = any(p["severity"] in BLOCKING or v["severity"] in BLOCKING for p, v in pairs)
            primary_blockers += len(_blockers(primary))
            refuted += len(_blockers(primary_only))
            disputed_reviews += bool(_blockers(primary_only))
            verifier_blockers += len(_blockers(verifier))
            missed += len(_blockers(verifier_only))
        else:
            confirmed_blocker = bool(_blockers(primary))
        if confirmed_blocker or is_escape:
            bad += 1
            caught += confirmed_blocker and outcome == "blocked"
        if outcome in ("merged", "reverted"):
            landed += 1
            escaped += is_escape
    return {
        "reviews": total,
        "verified": verified,
        "catchRate": _rate(caught, bad),
        "refutationRate": _rate(refuted, primary_blockers),
        "disputeRate": _rate(disputed_reviews, verified),
        "missRate": _rate(missed, verifier_blockers),
        "escapeRate": _rate(escaped, landed),
        "counts": {"bad": bad, "caught": caught, "landed": landed, "escaped": escaped,
                   "primaryBlockers": primary_blockers, "refuted": refuted,
                   "verifierBlockers": verifier_blockers, "missed": missed},
    }


def _hours(start, end):
    return (parse_iso(end) - parse_iso(start)).total_seconds() / 3600


def _stats(values) -> dict:
    if not values:
        return {"count": 0, "mean": None, "max": None}
    return {"count": len(values), "mean": round(mean(values), 2), "max": round(max(values), 2)}


def _d(x):
    return x if isinstance(x, dict) else x.to_dict()


def pipeline_metrics(runs, incidents, promotions, now=None) -> dict:
    """Pass rate, run durations, LKG age, reverts and promotion lead time.

    Optional per-run `durations` ({"<stage>" or "<stage>/<arch>": seconds}) are averaged per key.
    """
    runs = sorted((_d(r) for r in runs or []), key=lambda r: r.get("finishedAt") or r.get("startedAt") or "")
    incidents = [_d(i) for i in incidents or []]
    promotions = [_d(p) for p in promotions or []]

    passed = [r for r in runs if r.get("result") == RESULT_PASS]
    by_type = {}
    for r in runs:
        if r.get("result") != RESULT_PASS:
            key = r.get("failureType") or "unknown"
            by_type[key] = by_type.get(key, 0) + 1

    durations = [_hours(r["startedAt"], r["finishedAt"]) * 60 for r in runs
                 if r.get("startedAt") and r.get("finishedAt")]
    per_key = {}
    for r in runs:
        for key, seconds in (r.get("durations") or {}).items():
            per_key.setdefault(key, []).append(seconds / 60)

    # LKG age observed at each run: time since the previous passing run finished.
    ages, last_pass = [], None
    for r in runs:
        end = r.get("finishedAt")
        if not end:
            continue
        if last_pass:
            ages.append(_hours(last_pass, end))
        if r.get("result") == RESULT_PASS:
            last_pass = end
    lkg_age = _stats(ages)
    lkg_age["current"] = round(_hours(last_pass, utc_iso(now)), 2) if now and last_pass else None

    reverted = set()
    for i in incidents:
        reverted.update((i.get("revertPlan") or {}).get("revert") or [])
    resolve_hours = [_hours(i["openedAt"], i["resolvedAt"]) for i in incidents
                     if i.get("openedAt") and i.get("resolvedAt")]
    kinds = {}
    for i in incidents:
        kinds[i.get("kind", "")] = kinds.get(i.get("kind", ""), 0) + 1

    lead = []
    for p in promotions:
        start = p.get("lkgAt") or p.get("openedAt") or p.get("createdAt")
        if start and p.get("mergedAt"):
            lead.append(_hours(start, p["mergedAt"]))

    return {
        "runs": len(runs),
        "passRate": _rate(len(passed), len(runs)),
        "failuresByType": by_type,
        "runDurationMinutes": _stats(durations),
        "stageDurationMinutes": {k: _stats(v) for k, v in sorted(per_key.items())},
        "lkgAgeHours": lkg_age,
        "incidents": len(incidents),
        "incidentsByKind": kinds,
        "timeToResolveHours": _stats(resolve_hours),
        "reverts": len(reverted),
        "promotions": len(promotions),
        "promotionsMerged": len(lead),
        "promotionLeadTimeHours": _stats(lead),
    }
