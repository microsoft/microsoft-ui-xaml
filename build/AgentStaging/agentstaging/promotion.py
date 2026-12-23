"""Promotion cutter, manifest and promotion-failure policy (WI-49, WI-52, WI-52a, WI-54).

Spec §7, §23, §25, §28 and proposal §10.1/§10.1a.
"""

from datetime import datetime, timedelta, timezone
import re

from . import PROMOTE_BRANCH_PREFIX
from .models import LkgRecord, PipelineState, StagingCommit, parse_iso, utc_iso

IST = timezone(timedelta(hours=5, minutes=30))
MAX_ATTEMPTS = 3
INFRA_RERUN_DELAY = timedelta(hours=1)

INFRA = "infra"
PRE_EXISTING = "pre-existing-on-main"
BATCH = "batch-caused"
FLAKY = "flaky"

TASK_TAGS = {INFRA: "infra", PRE_EXISTING: "main-preexisting", BATCH: "batch", FLAKY: "flaky", "paused": "paused"}
RECIPIENTS = {
    INFRA: ["pipeline-owner", "infra-contacts"],
    PRE_EXISTING: ["pipeline-owner", "main-break-owners"],
    BATCH: ["culprit-pr-owner", "area-reviewers", "pipeline-owner"],
    FLAKY: ["pipeline-owner", "test-area-owner"],
    "paused": ["pipeline-owner", "em"],
}
FAILED_RESULTS = {"failed", "fail", "failure", "canceled", "cancelled"}


def _as(cls, value):
    return value if value is None or isinstance(value, cls) else cls.from_dict(value)


def _dt(value):
    if value is None or isinstance(value, datetime):
        return value
    return parse_iso(value)


def working_days_since(start, now):
    """Mon-Fri IST days after `start`'s day up to and including `now`'s day (0 without a start)."""
    start = _dt(start)
    if start is None:
        return 0
    day, end = start.astimezone(IST).date(), now.astimezone(IST).date()
    count = 0
    while day < end:
        day += timedelta(days=1)
        if day.weekday() < 5:
            count += 1
    return count


def should_cut(state, lkg, open_promotion, now, owners, last_promoted_sha=None, last_cut_at=None, recut=False,
               cut_shas=()):
    """Cut once per IST weekday at/after `schedules.promotionIst`, only from an LKG not cut before and only while
    staging is not frozen; `recut` allows the same-day re-cut."""
    state = _as(PipelineState, state) or PipelineState()
    lkg = _as(LkgRecord, lkg)
    if state.killSwitch:
        return False, f"kill switch on: {state.killSwitchReason}".rstrip(": ")
    if state.promotionPaused:
        return False, "promotion paused; run /promotion resume"
    if state.frozen:
        return False, "staging is frozen; promotion waits for a green run"
    if open_promotion:
        return False, "previous promotion PR is still open (no overlapping promotions)"
    if lkg is None:
        return False, "no LKG"
    if lkg.invalidated or not lkg.promotable:
        return False, f"LKG {lkg.tag} is not promotable"
    if last_promoted_sha and lkg.sha == last_promoted_sha:
        return False, f"LKG {lkg.sha} was already promoted"
    if recut:
        return True, f"re-cut from {lkg.tag}"
    if lkg.sha in set(cut_shas):
        return False, f"LKG {lkg.tag} was already cut; waiting for a newer LKG"

    now_ist = now.astimezone(IST)
    if now_ist.weekday() >= 5:
        return False, "no promotion on the weekend"
    slot = (owners.get("schedules") or {}).get("promotionIst", "08:00")
    hour, minute = (int(x) for x in slot.split(":"))
    if (now_ist.hour, now_ist.minute) < (hour, minute):
        return False, f"before the {slot} IST promotion slot"
    last = _dt(last_cut_at)
    if last is not None and last.astimezone(IST).date() == now_ist.date():
        return False, f"already cut on {now_ist.date().isoformat()} IST"
    return True, f"daily promotion from {lkg.tag}"


def ejected_in_window(commits, ejected):
    """Ejected PRs (`/eject`) still in a promotion window: present and not reverted by a later window commit
    (a revert names the PR in its title, e.g. `Revert #N (staging-break)` or `Revert "Title (#N)"`)."""
    ejected = set(ejected or ())
    present = []
    commits = [_as(StagingCommit, c) for c in commits]
    for i, c in enumerate(commits):
        if c.pr in ejected and c.kind != "revert" and not any(
                r.kind == "revert" and re.search(rf"#{c.pr}\b", r.title) for r in commits[i + 1:]):
            present.append(c.pr)
    return sorted(set(present))


def build_manifest(lkg, commits, main_reverts, now=None):
    lkg = _as(LkgRecord, lkg)
    cut_at = now or (_dt(lkg.createdAt) if lkg.createdAt else datetime.now(timezone.utc))
    cut_at = cut_at.astimezone(timezone.utc)

    raw = list(commits)
    prs = []
    by_sha = {}
    for item in raw:
        c = _as(StagingCommit, item)
        by_sha[c.sha] = c.pr
        if c.kind == "sync":
            continue
        entry = {"pr": c.pr, "title": c.title, "owner": c.owner or c.author, "agent": c.agent,
                 "model": c.model, "tests": list(c.tests), "kind": c.kind}
        if isinstance(item, dict) and item.get("areas"):
            entry["areas"] = list(item["areas"])
        prs.append(entry)

    reverted = set()
    for r in main_reverts or []:
        if r.get("relanded"):
            continue
        pr = r.get("pr") or by_sha.get(r.get("revertedSha"))
        if pr is not None:
            reverted.add(pr)

    return {
        "branch": PROMOTE_BRANCH_PREFIX + cut_at.strftime("%Y%m%d-%H%M"),
        "lkgTag": lkg.tag,
        "lkgSha": lkg.sha,
        "lkgRunId": lkg.runId,
        "createdAt": utc_iso(cut_at),
        "prs": prs,
        "revertedOnMain": sorted(reverted),
        "title": f"[Agent batch] {cut_at.strftime('%Y-%m-%d')} ({len(prs)} PRs)",
    }


def _cell(value):
    return str(value).replace("|", "\\|").replace("\n", " ")


def render_pr_body(manifest):
    lines = [
        f"Promotion of staging LKG `{manifest['lkgTag']}` (`{manifest['lkgSha']}`) to `main`.",
        "",
        "| PR | Title | Owner | Agent | Model | Areas | Tests |",
        "| --- | --- | --- | --- | --- | --- | --- |",
    ]
    for p in manifest["prs"]:
        lines.append(
            f"| #{p['pr']} | {_cell(p['title'])} | {_cell(p['owner'])} | {_cell(p['agent'])} | {_cell(p['model'])} "
            f"| {_cell(', '.join(p.get('areas', [])))} | {_cell(', '.join(p.get('tests', [])))} |"
        )
    if manifest.get("revertedOnMain"):
        lines += ["", "Reverted on main and not re-landed: " + ", ".join(f"#{p}" for p in manifest["revertedOnMain"])]
    lines += ["", "Merge method: true merge (do not squash)"]
    return "\n".join(lines) + "\n"


def _test_names(job):
    return {t["test"] if isinstance(t, dict) else t for t in job.get("failedTests") or []}


def classify_promotion_failure(jobs, main_status):
    failed = [j for j in jobs if str(j.get("result", "")).lower() in FAILED_RESULTS]
    if not failed:
        raise ValueError("no failed jobs to classify")
    product = [j for j in failed if not j.get("infra")]
    if not product:
        return INFRA

    main_failing = set(main_status.get("failingTests") or [])
    tests = set().union(*(_test_names(j) for j in product))
    build_failures = [j for j in product if not _test_names(j)]
    if build_failures:
        return BATCH if main_status.get("green", True) else PRE_EXISTING
    new = tests - main_failing
    if not new:
        return PRE_EXISTING
    if all(j.get("flaky") for j in product):
        return FLAKY
    return BATCH


def _common(pr, kind, attempts, notify_kind):
    tag = TASK_TAGS[notify_kind]
    return [
        {"type": "notify", "channel": "teams", "pr": pr, "kind": notify_kind,
         "recipients": RECIPIENTS[notify_kind], "dedupeKey": f"promotion:{pr}:{notify_kind}:{attempts}"},
        {"type": "update-status-comment", "pr": pr,
         "summary": f"Promotion attempt {attempts} failed: {kind}"},
        {"type": "create-or-update-ado-task", "key": f"promotion-pr-{pr}", "pr": pr,
         "title": f"[Promotion break] {kind} - promotion PR #{pr}",
         "tags": ["promotion-break", tag],
         "assignTo": "culprit-pr-owner" if notify_kind == BATCH else "pipeline-owner"},
    ]


def on_promotion_failure(record, kind, now):
    if kind not in TASK_TAGS or kind == "paused":
        raise ValueError(f"unknown promotion failure kind: {kind}")
    rec = dict(record)
    pr = rec.get("pr")
    rec["attempts"] = int(rec.get("attempts") or 0) + 1
    rec["lastFailure"] = kind
    rec["lastFailureAt"] = utc_iso(now)
    rec["history"] = list(rec.get("history") or []) + [{"at": utc_iso(now), "kind": kind}]

    if rec["attempts"] >= MAX_ATTEMPTS:
        rec["state"] = "paused"
        actions = [{"type": "pause-promotion", "reason": f"{rec['attempts']} failed promotion attempts",
                    "pr": pr}]
        actions += _common(pr, kind, rec["attempts"], "paused")
        actions[-1]["tags"].append(TASK_TAGS[kind])
        return rec, actions

    actions = _common(pr, kind, rec["attempts"], kind)
    if kind == INFRA:
        reruns = int(rec.get("infraReruns") or 0)
        if reruns < 1:
            rec["infraReruns"] = reruns + 1
            rec["state"] = "waiting-infra-rerun"
            actions.append({"type": "rerun-failed-jobs", "pr": pr, "notBefore": utc_iso(now + INFRA_RERUN_DELAY)})
        else:
            rec["state"] = "awaiting-owner-decision"
    elif kind == PRE_EXISTING:
        rec["state"] = "blocked-by-main"
        actions.append({"type": "add-label", "pr": pr, "label": "blocked-by-main"})
        actions.append({"type": "requeue-when-main-green", "pr": pr})
    elif kind == BATCH:
        rec["state"] = "closed-batch-caused"
        # Cleanup first: it must not depend on the culprit-search dispatch.
        actions += [
            {"type": "close-pr", "pr": pr, "reason": "batch-caused promotion failure"},
            {"type": "mark-lkgs-not-promotable", "pr": pr, "fromLkgSha": rec.get("lkgSha"),
             "containing": "culprit"},
            {"type": "record-staging-escape", "pr": pr},
            {"type": "recut-promotion", "sameDay": True, "after": "next LKG with fix or revert",
             "manifestDeltaFrom": pr},
            {"type": "culprit-search", "scope": "promotion-manifest", "pr": pr},
        ]
    else:
        rec["state"] = "awaiting-owner-decision"
    return rec, actions
