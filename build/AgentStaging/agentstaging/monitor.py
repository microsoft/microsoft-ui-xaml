"""Promotion Monitor Agent, deterministic core (WI-52b, spec §24, proposal §10.2).

`record` is the monitor's per-PR memory, updated by the caller from the returned actions:
`reruns` {buildId: count}, `classified` ["buildId:attempt:result"], `reminded`, `escalated`, `promotion`
(the promotion.on_promotion_failure record), optional `mainStatus`, and `amendments`/`amendedAt` from
`/promotion amend` (promotion.amend). `pr["approvals"]` holds logins or {login, submittedAt}; after an amendment only
approvals submitted after it count, and approvals from `pr["batchAuthors"]` (authors of the promoted PRs) never
count. `pr["unresolvedThreads"]` (None when unreadable), `pr["requiredChecks"]` (from
pipeline-owners.json `promotionRequiredChecks`) and `pr["draft"]` gate the merge. monitor_step never pushes; the
caller's refresh with main (cli.cmd_promotion_monitor) is the only push and is recorded as an amendment.
"""

from datetime import timedelta
import re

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


def _time(text):
    """parse_iso for GitHub/ADO timestamps, which may carry fractional seconds."""
    return parse_iso(re.sub(r"\.\d+(?=Z$)", "", str(text)))


def _approvals(pr, amended_at):
    """Distinct approving logins; after an amendment only approvals submitted after it count, and the authors of the
    promoted PRs never count (they review their own changes)."""
    authors = {str(a).lower() for a in pr.get("batchAuthors") or []}
    out = set()
    for approval in pr.get("approvals") or []:
        login, at = ((approval.get("login"), approval.get("submittedAt")) if isinstance(approval, dict)
                     else (approval, None))
        if amended_at and (not at or _time(at) <= _time(amended_at)):
            continue
        if str(login).lower() in authors:
            continue
        out.add(str(login).lower())
    return out


def _before_amendment(run, amended_at):
    """A completed run that finished before the latest amendment did not validate the accepted commits."""
    if not amended_at or str(run.get("status", "completed")).lower() != "completed":
        return False
    return not run.get("finishTime") or _time(run["finishTime"]) <= _time(amended_at)


def monitor_step(pr, runs, record, now):
    number = pr.get("number")
    actions = []
    notes = []
    amendments = record.get("amendments") or []
    amended_at = record.get("amendedAt") or ""
    approvals = _approvals(pr, amended_at)
    required = int(pr.get("requiredApprovals") or 2)
    expected = pr.get("expectedHeadSha")

    def finish():
        summary = promotion.MERGE_METHOD_WARNING + "\n\n" + " ".join(notes)
        if amendments:
            summary += "\n\n" + promotion.render_amendments(amendments)
        actions.append({"type": "update-status-comment", "pr": number, "summary": summary})
        return actions

    if expected and pr.get("headSha") != expected:
        notes.append(f"Head {pr.get('headSha')} does not match expected {expected}; monitoring stopped. If the new "
                     "commits are intentional review fixes, a pipeline owner accepts them with "
                     "`/promotion amend <reason>` on this PR.")
        actions.append({"type": "notify", "pr": number, "recipients": ["pipeline-owner"], "severity": "high",
                        "reason": "unexpected-head", "headSha": pr.get("headSha"), "expectedHeadSha": expected,
                        "body": f"Promotion PR #{number} head moved from {expected} to {pr.get('headSha')}; "
                                "monitoring stopped. If the commits are intentional review fixes, accept them with "
                                "`/promotion amend <reason>` on the PR; otherwise investigate the push."})
        actions.append({"type": "stop-monitoring", "pr": number, "reason": "unexpected-head"})
        return finish()

    candidate = pr.get("mergeCommitSha")
    # Only runs of the live merge candidate count; after main moves, older runs are stale. Until GitHub reports a
    # candidate no run is attributable, so nothing run-based happens. After an amendment, a run must also complete
    # after it.
    current = [r for r in runs if candidate and r.get("sourceVersion") == candidate
               and not _before_amendment(r, amended_at)]
    run = max(current, key=lambda r: r.get("id", 0)) if current else None
    # A retry keeps the build id and leaves the previous result until it completes, so only a completed attempt counts.
    run_failed = (run is not None and str(run.get("result", "")).lower() in promotion.FAILED_RESULTS
                  and str(run.get("status", "completed")).lower() == "completed")
    run_actions = len(actions)
    if not candidate:
        notes.append("GitHub has not computed a merge candidate yet; waiting.")
    elif run is None:
        notes.append(f"No pipeline run for merge candidate {candidate} yet"
                     + (f" (runs that finished before amendment {len(amendments)} do not count)." if any(
                         r.get("sourceVersion") == candidate for r in runs) and amended_at else "."))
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

    # The review clock restarts at the latest amendment, whose earlier approvals no longer count.
    since = amended_at or pr.get("openedAt")
    if len(approvals) < required and since:
        age = now - _time(since)
        if age >= ESCALATE_AFTER and not record.get("escalated"):
            actions.append({"type": "escalate", "pr": number, "recipients": ["pipeline-owner"],
                            "reason": f"{len(approvals)}/{required} approvals after 24h"})
        elif age >= REMIND_AFTER and not record.get("reminded") and age < ESCALATE_AFTER:
            actions.append({"type": "remind-reviewers", "pr": number,
                            "reason": f"{len(approvals)}/{required} approvals after 8h"})
    if amendments:
        notes.append(f"Approvals after amendment {len(amendments)}: {len(approvals)}/{required} (approvals submitted "
                     "before it no longer count).")
    else:
        notes.append(f"Approvals {len(approvals)}/{required}.")
    authors = {str(x).lower() for x in pr.get("batchAuthors") or []}
    not_counted = sorted({str(x.get("login") if isinstance(x, dict) else x) for x in pr.get("approvals") or []
                          if str(x.get("login") if isinstance(x, dict) else x).lower() in authors}, key=str.lower)
    if not_counted:
        notes.append("Not counted (authors of promoted PRs): " + ", ".join("@" + x for x in not_counted) + ".")

    # A skipped check did not apply to this PR (e.g. staging-merge-gate, whose job only runs for staging PRs but is
    # also triggered by reviews on main PRs). Any other non-success conclusion, including pending, still blocks.
    all_checks = pr.get("checks") or {}
    checks = {n: c for n, c in all_checks.items() if c != "skipped"}
    green = bool(checks) and all(c == "success" for c in checks.values())
    # main's ruleset is bypassed by the merging identity, so the monitor enforces its rules itself: every configured
    # required check present and successful on the head, and every review thread resolved (fail closed).
    required_checks = list(pr.get("requiredChecks") or [])
    missing = [n for n in required_checks if n not in all_checks]
    unsuccessful = [f"{n} ({all_checks[n]})" for n in required_checks if n in all_checks and all_checks[n] != "success"]
    threads = pr.get("unresolvedThreads")
    threads_read = isinstance(threads, int) and not isinstance(threads, bool)
    threads_ok = threads_read and threads == 0
    # The pipeline builds refs/pull/N/merge, so a run only counts when it validated the live merge candidate.
    validated = (run is not None and str(run.get("result", "")).lower() == "succeeded"
                 and str(run.get("status", "completed")).lower() == "completed"
                 and bool(candidate) and run.get("sourceVersion") == candidate)
    if (green and validated and len(approvals) >= required and pr.get("mergeable") is not False
            and not missing and not unsuccessful and threads_ok and not pr.get("draft")):
        # `candidate` lets the executor re-read the PR and defer if main moved since this read.
        actions.append({"type": "merge", "pr": number, "method": "merge", "candidate": candidate,
                        "expectedHeadSha": expected or pr.get("headSha")})
        notes.append("All checks green; merge requested.")
    else:
        if pr.get("draft"):
            notes.append("The PR is a draft (it conflicts with main or awaits an owner); it is not merged until it is "
                         "marked ready for review.")
        if run is not None and not run_failed and not validated:
            notes.append(f"No completed successful run for merge candidate {candidate or 'unknown'}.")
        pending = sorted(n for n, c in checks.items() if c != "success")
        if pending:
            notes.append("Checks not green: " + ", ".join(pending) + ".")
        if missing:
            notes.append("Required check(s) missing: " + ", ".join(missing) + ".")
        if unsuccessful:
            notes.append("Required check(s) not successful: " + ", ".join(unsuccessful) + ".")
        if not threads_read:
            notes.append("Review threads could not be read; not merging until they can be checked.")
        elif threads:
            notes.append(f"{threads} unresolved review thread(s); resolve them before the merge.")
    return finish()


RECONNECT_RUNBOOK = "Reconnect staging after a squash-merged promotion"
RECONNECT_FIX = ("Reconnect staging: merge main into staging taking main's staging-infrastructure files (runbook: "
                 f"{RECONNECT_RUNBOOK}, docs/agent-staging/runbooks.md), then push the merge as a fast-forward of "
                 "staging. Until then every sync from main conflicts.")


def on_promotion_merged(number, merge_sha, parents):
    """(record fields, actions) for a promotion PR found merged; `parents` are its merge commit's parents (None when
    the commit could not be read).

    Only a true merge (2 parents) keeps main and staging connected. A squash or rebase leaves 1 parent and cuts the
    history link, so every later sync from main conflicts; the pipeline owners are told how to reconnect.
    """
    if parents and len(parents) >= 2:
        return {"mergedAs": "merge", "mergeCommitSha": merge_sha}, []
    if parents:
        fields, reason = {"mergedAs": "squash", "mergeCommitSha": merge_sha}, "promotion-squash-merged"
        title = "Promotion PR was squash-merged: reconnect staging"
        body = (f"Promotion PR #{number} was squash- or rebase-merged ({merge_sha} has {len(parents)} parent), not "
                f"merged with a merge commit. The history link between main and staging is cut. {RECONNECT_FIX}")
    else:
        fields, reason = {"mergedAs": "unknown", "mergeCommitSha": merge_sha}, "promotion-merge-unverified"
        title = "Promotion PR merge method could not be verified"
        body = (f"Promotion PR #{number} merged, but its merge commit {merge_sha or '(none)'} could not be read to "
                "verify it is a merge commit with 2 parents. Check it; if it has 1 parent (squash or rebase), "
                + RECONNECT_FIX[0].lower() + RECONNECT_FIX[1:])
    return fields, [{"type": "notify", "pr": number, "recipients": ["pipeline-owner"], "severity": "high",
                     "reason": reason, "mergeCommitSha": merge_sha, "title": title, "body": body}]
