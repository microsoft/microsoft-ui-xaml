"""Promotion Monitor Agent, deterministic core (WI-52b, spec §24, proposal §10.2).

`record` is the monitor's per-PR memory, updated by the caller from the returned actions:
`reruns` {buildId: count}, `classified` ["buildId:attempt:result"], `reminded`, `escalated`, `promotion`
(the promotion.on_promotion_failure record) and optional `mainStatus`. Nothing is ever pushed.
"""

from datetime import timedelta

from . import promotion
from .models import parse_iso

MAX_RERUNS = 2
REMIND_AFTER = timedelta(hours=8)
ESCALATE_AFTER = timedelta(hours=24)
VALIDATION_QUEUE_TIMEOUT = timedelta(minutes=30)
MAX_VALIDATION_REQUESTS = 3


def _failed(job):
    return str(job.get("result", "")).lower() in promotion.FAILED_RESULTS


def _is_build(job):
    kind = job.get("kind")
    if kind:
        return kind == "build"
    return "build" in str(job.get("name", "")).lower() and not job.get("failedTests")


def _validation_request(number, candidate, record, now, notes):
    """`/azp run` for a candidate with no run; retry if no run appears in time, then tell the owner."""
    if record.get("validationRequestedFor") != candidate:
        notes.append("Pipeline run requested.")
        return [{"type": "request-pr-validation", "pr": number, "candidate": candidate, "attempt": 1}]
    requested_at = record.get("validationRequestedAt")
    if requested_at and now - parse_iso(requested_at) < VALIDATION_QUEUE_TIMEOUT:
        notes.append("Waiting for the requested run to queue.")
        return []
    attempts = int(record.get("validationRequests") or 1)
    if attempts < MAX_VALIDATION_REQUESTS:
        notes.append(f"No run queued after the request; requesting again ({attempts + 1}/{MAX_VALIDATION_REQUESTS}).")
        return [{"type": "request-pr-validation", "pr": number, "candidate": candidate, "attempt": attempts + 1}]
    if record.get("validationEscalatedFor") == candidate:
        notes.append("No run queued for this candidate; pipeline owner notified.")
        return []
    notes.append("No run queued after repeated requests; pipeline owner notified.")
    return [{"type": "notify", "pr": number, "recipients": ["pipeline-owner"], "severity": "high",
             "reason": "pr-validation-not-queued", "candidate": candidate,
             "body": f"WinUI-GitHub-PR did not start for promotion PR #{number} (merge candidate {candidate}) after "
                     f"{MAX_VALIDATION_REQUESTS} `/azp run` requests. Start the run manually or check the trigger."},
            {"type": "record-validation-escalation", "pr": number, "candidate": candidate}]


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
    # Only runs of the live merge candidate count; after main moves, older runs are stale. Until GitHub reports a
    # candidate no run is attributable, so nothing run-based happens.
    current = [r for r in runs if candidate and r.get("sourceVersion") == candidate]
    run = max(current, key=lambda r: r.get("id", 0)) if current else None
    # A retry keeps the build id and leaves the previous result until it completes, so only a completed attempt counts.
    run_failed = (run is not None and str(run.get("result", "")).lower() in promotion.FAILED_RESULTS
                  and str(run.get("status", "completed")).lower() == "completed")
    run_actions = len(actions)
    if not candidate:
        notes.append("GitHub has not computed a merge candidate yet; waiting.")
    elif run is None:
        notes.append(f"No pipeline run for merge candidate {candidate} yet.")
        actions.extend(_validation_request(number, candidate, record, now, notes))
    elif not run_failed:
        notes.append(f"Build {run.get('id')} attempt {run.get('attempt', 1)}: {run.get('result')}.")
    else:
        build_id = run.get("id")
        # In-place retries keep the build id; each completed attempt is a separate failure to classify.
        failure_key = f"{build_id}:{run.get('attempt', 1)}:{str(run.get('result', '')).lower()}"
        failed = [j for j in run.get("jobs") or [] if _failed(j)]
        test_jobs = [j for j in failed if not _is_build(j) and not j.get("infra")]
        reruns = int((record.get("reruns") or {}).get(str(build_id), 0))
        only_tests = test_jobs and len(test_jobs) == len(failed)
        if only_tests and reruns < MAX_RERUNS:
            actions.append({"type": "rerun-failed-jobs", "pr": number, "buildId": build_id,
                            "jobs": [j.get("name") for j in test_jobs], "rerun": reruns + 1})
            notes.append(f"Build {build_id}: test jobs failed; rerun {reruns + 1}/{MAX_RERUNS} requested.")
        elif failure_key in (record.get("classified") or []):
            notes.append(f"Build {build_id} attempt {run.get('attempt', 1)} failure already handled.")
        else:
            main_status = pr.get("mainStatus") or record.get("mainStatus") or {"failingTests": [], "green": True}
            kind = promotion.classify_promotion_failure(failed or run.get("jobs") or [], main_status)
            prev = record.get("promotion") or {"pr": number, "attempts": record.get("promotionAttempts", 0)}
            rec, follow = promotion.on_promotion_failure(prev, kind, now)
            actions.extend(a for a in follow if a["type"] != "update-status-comment")
            actions.append({"type": "update-promotion-record", "pr": number, "buildId": build_id,
                            "failureKey": failure_key, "classification": kind, "record": rec})
            notes.append(f"Build {build_id} failed after {reruns + 1} attempt(s): {kind}; state {rec.get('state')}.")

    if run_failed:
        # Failure handling is bound to the candidate the failed run built; the executor drops it if main moved.
        for action in actions[run_actions:]:
            action.setdefault("candidate", candidate)

    if len(approvals) < required and pr.get("openedAt"):
        age = now - parse_iso(pr["openedAt"])
        if age >= ESCALATE_AFTER and not record.get("escalated"):
            actions.append({"type": "escalate", "pr": number, "recipients": ["pipeline-owner"],
                            "reason": f"{len(approvals)}/{required} approvals after 24h"})
        elif age >= REMIND_AFTER and not record.get("reminded") and age < ESCALATE_AFTER:
            actions.append({"type": "remind-reviewers", "pr": number,
                            "reason": f"{len(approvals)}/{required} approvals after 8h"})
    notes.append(f"Approvals {len(approvals)}/{required}.")

    # A skipped check did not apply to this PR (e.g. staging-merge-gate, whose job only runs for staging PRs but is
    # also triggered by reviews on main PRs). Any other non-success conclusion, including pending, still blocks.
    checks = {n: c for n, c in (pr.get("checks") or {}).items() if c != "skipped"}
    green = bool(checks) and all(c == "success" for c in checks.values())
    # The pipeline builds refs/pull/N/merge, so a run only counts when it validated the live merge candidate.
    validated = (run is not None and str(run.get("result", "")).lower() == "succeeded"
                 and str(run.get("status", "completed")).lower() == "completed"
                 and bool(candidate) and run.get("sourceVersion") == candidate)
    if green and validated and len(approvals) >= required and pr.get("mergeable") is not False:
        # `candidate` lets the executor re-read the PR and defer if main moved since this read.
        actions.append({"type": "merge", "pr": number, "method": "merge", "candidate": candidate,
                        "expectedHeadSha": expected or pr.get("headSha")})
        notes.append("All checks green; merge requested.")
    else:
        if run is not None and not run_failed and not validated:
            notes.append(f"No completed successful run for merge candidate {candidate or 'unknown'}.")
        pending = sorted(n for n, c in checks.items() if c != "success")
        if pending:
            notes.append("Checks not green: " + ", ".join(pending) + ".")
    return finish()
