"""Promotion Monitor Agent, deterministic core (WI-52b, spec §24, proposal §10.2).

`record` is the monitor's per-PR memory, updated by the caller from the returned actions:
`reruns` {buildId: count}, `classified` [buildId], `reminded`, `escalated`, `promotion`
(the promotion.on_promotion_failure record) and optional `mainStatus`. Nothing is ever pushed.
"""

from datetime import timedelta

from . import promotion
from .models import parse_iso

MAX_RERUNS = 2
REMIND_AFTER = timedelta(hours=8)
ESCALATE_AFTER = timedelta(hours=24)


def _failed(job):
    return str(job.get("result", "")).lower() in promotion.FAILED_RESULTS


def _is_build(job):
    kind = job.get("kind")
    if kind:
        return kind == "build"
    return "build" in str(job.get("name", "")).lower() and not job.get("failedTests")


def monitor_step(pr, runs, record, now):
    number = pr.get("number")
    actions = []
    notes = []
    approvals = {str(a).lower() for a in pr.get("approvals") or []}
    required = int(pr.get("requiredApprovals") or 2)
    expected = pr.get("expectedHeadSha")

    def finish():
        actions.append({"type": "update-status-comment", "pr": number, "summary": " ".join(notes)})
        return actions

    if expected and pr.get("headSha") != expected:
        notes.append(f"Head {pr.get('headSha')} does not match expected {expected}; monitoring stopped.")
        actions.append({"type": "notify", "pr": number, "recipients": ["pipeline-owner"], "severity": "high",
                        "reason": "unexpected-head", "headSha": pr.get("headSha"), "expectedHeadSha": expected})
        actions.append({"type": "stop-monitoring", "pr": number, "reason": "unexpected-head"})
        return finish()

    candidate = pr.get("mergeCommitSha")
    # Only runs of the live merge candidate count; after main moves, older runs are stale.
    current = [r for r in runs if r.get("sourceVersion") == candidate] if candidate else list(runs)
    run = max(current, key=lambda r: r.get("id", 0)) if current else None
    run_failed = run is not None and str(run.get("result", "")).lower() in promotion.FAILED_RESULTS
    if run is None:
        notes.append("No pipeline run for the current merge candidate yet.")
        if candidate and record.get("validationRequestedFor") != candidate:
            actions.append({"type": "request-pr-validation", "pr": number, "candidate": candidate})
            notes.append("Pipeline run requested.")
    elif not run_failed:
        notes.append(f"Build {run.get('id')} attempt {run.get('attempt', 1)}: {run.get('result')}.")
    else:
        build_id = run.get("id")
        failed = [j for j in run.get("jobs") or [] if _failed(j)]
        test_jobs = [j for j in failed if not _is_build(j) and not j.get("infra")]
        reruns = int((record.get("reruns") or {}).get(str(build_id), 0))
        only_tests = test_jobs and len(test_jobs) == len(failed)
        if only_tests and reruns < MAX_RERUNS:
            actions.append({"type": "rerun-failed-jobs", "pr": number, "buildId": build_id,
                            "jobs": [j.get("name") for j in test_jobs], "rerun": reruns + 1})
            notes.append(f"Build {build_id}: test jobs failed; rerun {reruns + 1}/{MAX_RERUNS} requested.")
        elif build_id in (record.get("classified") or []):
            notes.append(f"Build {build_id} failure already handled.")
        else:
            main_status = pr.get("mainStatus") or record.get("mainStatus") or {"failingTests": [], "green": True}
            kind = promotion.classify_promotion_failure(failed or run.get("jobs") or [], main_status)
            prev = record.get("promotion") or {"pr": number, "attempts": record.get("promotionAttempts", 0)}
            rec, follow = promotion.on_promotion_failure(prev, kind, now)
            actions.extend(a for a in follow if a["type"] != "update-status-comment")
            actions.append({"type": "update-promotion-record", "pr": number, "buildId": build_id,
                            "classification": kind, "record": rec})
            notes.append(f"Build {build_id} failed after {reruns + 1} attempt(s): {kind}; state {rec.get('state')}.")

    if len(approvals) < required and pr.get("openedAt"):
        age = now - parse_iso(pr["openedAt"])
        if age >= ESCALATE_AFTER and not record.get("escalated"):
            actions.append({"type": "escalate", "pr": number, "recipients": ["pipeline-owner"],
                            "reason": f"{len(approvals)}/{required} approvals after 24h"})
        elif age >= REMIND_AFTER and not record.get("reminded") and age < ESCALATE_AFTER:
            actions.append({"type": "remind-reviewers", "pr": number,
                            "reason": f"{len(approvals)}/{required} approvals after 8h"})
    notes.append(f"Approvals {len(approvals)}/{required}.")

    checks = pr.get("checks") or {}
    green = bool(checks) and all(c == "success" for c in checks.values())
    # The pipeline builds refs/pull/N/merge, so a run only counts when it validated the live merge candidate.
    validated = (run is not None and str(run.get("result", "")).lower() == "succeeded"
                 and str(run.get("status", "completed")).lower() == "completed"
                 and bool(candidate) and run.get("sourceVersion") == candidate)
    if green and validated and len(approvals) >= required and pr.get("mergeable") is not False:
        actions.append({"type": "merge", "pr": number, "method": "merge", "expectedHeadSha": expected or pr.get("headSha")})
        notes.append("All checks green; merge requested.")
    else:
        if run is not None and not run_failed and not validated:
            notes.append(f"No completed successful run for merge candidate {candidate or 'unknown'}.")
        pending = sorted(n for n, c in checks.items() if c != "success")
        if pending:
            notes.append("Checks not green: " + ", ".join(pending) + ".")
    return finish()
