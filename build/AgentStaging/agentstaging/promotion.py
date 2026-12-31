"""Promotion cutter, manifest and promotion-failure policy (WI-49, WI-52, WI-52a, WI-54).

Spec §7, §23, §25, §28 and proposal §10.1/§10.1a.
"""

from datetime import datetime, timedelta, timezone
import re

from . import MAIN_BRANCH, PROMOTE_BRANCH_PREFIX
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


def revert_targets(title):
    """PR numbers a revert's title explicitly reverts, never every `#N` it mentions:
    `Revert #A, #B (staging-break)` (the pipeline's revert PRs) -> {A, B};
    `Revert "Original title (#N)"` (GitHub's revert button) -> {N}, the original title's own trailing PR number.
    The revert PR's own `(#M)` that a squash merge appends is never a target."""
    title = title or ""
    quoted = re.match(r'^Revert "(.*)"', title)
    if quoted:
        own = re.search(r"\(#(\d+)\)\s*$", quoted.group(1))
        return {int(own.group(1))} if own else set()
    listed = re.match(r"^Revert\s+((?:#\d+\s*,\s*)*#\d+)\b", title)
    return {int(n) for n in re.findall(r"#(\d+)", listed.group(1))} if listed else set()


def _sha_match(a, b):
    return bool(a) and bool(b) and (a.startswith(b) or b.startswith(a))


def _reverts(revert, commit):
    """Whether `revert` reverts `commit`: by sha (`This reverts commit <sha>`) or by an explicit title target."""
    if any(_sha_match(commit.sha, s) for s in revert.reverts or ()):
        return True
    return bool(commit.pr) and commit.pr in revert_targets(revert.title)


def ejected_in_window(commits, ejected):
    """Ejected PRs (`/eject`) still in a promotion window: present and not reverted by a later window commit
    (see `revert_targets` for how a revert names what it reverts)."""
    ejected = set(ejected or ())
    commits = [_as(StagingCommit, c) for c in commits]
    pairs = _reverted_pairs(commits)
    return sorted({c.pr for i, c in enumerate(commits) if c.pr in ejected and c.kind != "revert" and i not in pairs})


def _reverted_pairs(commits):
    """{index of a window commit reverted later in the window: index of its revert}. A revert names what it reverts
    by sha in its message or explicitly in its title (`revert_targets`); a PR merely mentioned is not reverted.
    Reverts are applied newest first, so a revert that is itself reverted later in the window no longer cancels its
    target: #10, then #12 reverting #10, then #15 reverting #12 leaves #10's change in (#12 and #15 cancel out)."""
    pairs = {}
    for j in range(len(commits) - 1, -1, -1):
        r = commits[j]
        if r.kind != "revert" or j in pairs:
            continue
        for i, c in enumerate(commits[:j]):
            if c.pr != r.pr and i not in pairs and _reverts(r, c):
                pairs[i] = j
    return pairs


def reverted_in_window(commits):
    """PRs whose commit is reverted by a later commit of the same window."""
    commits = [_as(StagingCommit, c) for c in commits]
    return sorted({commits[i].pr for i in _reverted_pairs(commits)})


def promoted_commits(commits, ejected=()):
    """The window commits a promotion carries: no sync merges (main's own changes), no ejected PR and no PR reverted
    later in the window. A revert is dropped too when every PR it names was reverted in this window (net no change);
    a revert of something already on main is promoted."""
    commits = [_as(StagingCommit, c) for c in commits]
    ejected = set(ejected or ())
    pairs = _reverted_pairs(commits)
    dropped = set(pairs)
    for j in set(pairs.values()):
        # Net zero only when everything the revert targets was reverted inside this window.
        paired = [commits[i] for i, k in pairs.items() if k == j]
        outside_shas = [s for s in commits[j].reverts or () if not any(_sha_match(c.sha, s) for c in paired)]
        if not outside_shas and revert_targets(commits[j].title) <= {c.pr for c in paired}:
            dropped.add(j)
    return [c for i, c in enumerate(commits)
            if c.kind != "sync" and i not in dropped and not (c.pr and c.pr in ejected)]


MAX_TITLE_LENGTH = 120
OTHER_AREA = "Other"


def _plural(n, word):
    return f"{n} {word}{'' if n == 1 else 's'}"


def promotion_title(cut_at, prs, area_names=None):
    """`[Agent batch] <date>: <areas by PR count> - <N PRs>`, or the PR's own title for a single-PR batch."""
    prefix = f"[Agent batch] {cut_at.strftime('%Y-%m-%d')}"
    changes = [p for p in prs if p.get("kind") != "revert"]
    reverts = len(prs) - len(changes)
    count = _plural(len(changes), "PR") + (f", {_plural(reverts, 'revert')}" if reverts else "")
    if len(changes) == 1 and not reverts:
        title = f"{prefix}: {changes[0]['title']}"
        return title if len(title) <= MAX_TITLE_LENGTH else title[:MAX_TITLE_LENGTH - 1].rstrip() + "…"
    if not changes:
        return f"{prefix}: {count}"
    names = area_names or {}
    counts = {}
    for p in changes:
        for area in p.get("areas") or [OTHER_AREA]:
            name = names.get(area, area)
            counts[name] = counts.get(name, 0) + 1
    ordered = sorted(counts, key=lambda n: (n == OTHER_AREA, -counts[n], n))
    if ordered == [OTHER_AREA]:
        return f"{prefix}: {count}"
    title = ""
    for shown in range(1, len(ordered) + 1):
        rest = len(ordered) - shown
        more = f" +{rest} more {'area' if rest == 1 else 'areas'}" if rest else ""
        text = f"{prefix}: {', '.join(f'{n} ({counts[n]})' for n in ordered[:shown])}{more} - {count}"
        if title and len(text) > MAX_TITLE_LENGTH:
            break
        title = text
    return title


def build_manifest(lkg, commits, main_reverts, now=None, area_owners=None, authors=None):
    """`authors` maps a PR number to the GitHub logins that wrote it (PR author and `PR-Owner:`); `area_owners`
    (.github/area-owners.yml) gives each PR's areas from its files."""
    from . import area_tests

    lkg = _as(LkgRecord, lkg)
    cut_at = now or (_dt(lkg.createdAt) if lkg.createdAt else datetime.now(timezone.utc))
    cut_at = cut_at.astimezone(timezone.utc)
    authors = authors or {}

    raw = list(commits)
    prs = []
    by_sha = {}
    for item in raw:
        c = _as(StagingCommit, item)
        by_sha[c.sha] = c.pr
        if c.kind == "sync":
            continue
        logins = list(authors.get(c.pr) or [])
        entry = {"pr": c.pr, "title": c.title, "owner": c.owner or (logins[0] if logins else c.author),
                 "agent": c.agent, "model": c.model, "tests": list(c.tests), "kind": c.kind, "authors": logins}
        if isinstance(item, dict) and item.get("areas"):
            entry["areas"] = list(item["areas"])
        elif area_owners and c.files:
            entry["areas"] = area_tests.areas_for_files(c.files, area_owners)
        prs.append(entry)
    area_names = {a["id"]: a.get("name") or a["id"] for a in (area_owners or {}).get("areas") or []
                  if any(a["id"] in p.get("areas", []) for p in prs)}
    batch_authors = sorted({login for p in prs for login in p["authors"]}, key=str.lower)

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
        "areaNames": area_names,
        "authors": batch_authors,
        "title": promotion_title(cut_at, prs, area_names),
    }


def _cell(value):
    return str(value).replace("|", "\\|").replace("\n", " ")


# Shown first in the promotion PR description and the monitor's status comment. A squash or rebase cuts the history
# link between main and staging, after which every sync from main conflicts.
MERGE_METHOD_WARNING = (
    "> [!IMPORTANT]\n"
    "> Merge this PR only with **\"Create a merge commit\"**. The Promotion Monitor merges it automatically once it is "
    "approved and green.\n"
    "> **Never squash or rebase it**: that breaks the history between `main` and staging, and every sync from main "
    "conflicts until staging is reconnected (runbook: *Reconnect staging after a squash-merged promotion*)."
)


def render_pr_body(manifest):
    lines = [
        MERGE_METHOD_WARNING,
        "",
        f"Promotion of staging LKG `{manifest['lkgTag']}` (`{manifest['lkgSha']}`) to `main`.",
        "",
        "| PR | Title | Owner | Agent | Model | Areas | Tests |",
        "| --- | --- | --- | --- | --- | --- | --- |",
    ]
    names = manifest.get("areaNames") or {}
    for p in manifest["prs"]:
        areas = ", ".join(names.get(a, a) for a in p.get("areas", []))
        lines.append(
            f"| #{p['pr']} | {_cell(p['title'])} | {_cell(p['owner'])} | {_cell(p['agent'])} | {_cell(p['model'])} "
            f"| {_cell(areas)} | {_cell(', '.join(p.get('tests', [])))} |"
        )
    if manifest.get("authors"):
        lines += ["", "Authors of the included PRs are requested as reviewers to confirm their changes; their approvals "
                      "do not count toward the 2 required approvals."]
    if manifest.get("revertedOnMain"):
        lines += ["", "Reverted on main and not re-landed: " + ", ".join(f"#{p}" for p in manifest["revertedOnMain"])]
    if manifest.get("conflictsWithMain"):
        lines += ["", "### Conflicts with main", "",
                  f"Merging `{MAIN_BRANCH}` into this LKG conflicts, so this PR is a draft whose branch is the LKG "
                  "itself and the Promotion Monitor will not merge it. Conflicting files:", ""]
        lines += [f"- `{f}`" for f in manifest["conflictsWithMain"]]
        lines += ["", f"A pipeline owner merges `{MAIN_BRANCH}` into this branch, resolves the conflicts and pushes "
                      "(never force-push), then comments `/promotion amend <reason>` here and marks the PR ready for "
                      "review. The amendment needs new approvals and a new validated run."]
    return "\n".join(lines) + "\n"


AMENDMENTS_MARKER = "<!-- agent-staging-amendments -->"


def render_amendments(amendments):
    """Markdown list of the commits accepted on the promotion PR with `/promotion amend` ("" when none)."""
    if not amendments:
        return ""
    lines = ["### Amendments", ""]
    for i, a in enumerate(amendments, 1):
        lines.append(f"{i}. {a.get('at', '')} by @{str(a.get('actor', '')).lstrip('@')}: {_cell(a.get('reason', ''))} "
                     f"(`{str(a.get('fromSha', ''))[:12]}` to `{str(a.get('toSha', ''))[:12]}`)")
        for c in a.get("commits") or []:
            lines.append(f"   - `{str(c.get('sha', ''))[:12]}` {_cell(c.get('title', ''))} ({_cell(c.get('author', ''))})")
    return "\n".join(lines)


def with_amendments(body, amendments):
    """PR body with its Amendments section (kept last, after AMENDMENTS_MARKER) replaced."""
    base = (body or "").split(AMENDMENTS_MARKER)[0].rstrip()
    return f"{base}\n\n{AMENDMENTS_MARKER}\n{render_amendments(amendments)}\n"


def amend(record, pr, comparison, actor, reason, now, since=None):
    """`/promotion amend`: accept the promotion PR's current head when it builds on the cut LKG.

    `pr` is the GitHub pull request and `comparison` GitHub's compare of the LKG sha with that head. `since`, GitHub's
    compare of the accepted head with the new one, lists the amendment's commits when the accepted head is not the
    LKG (the cut or a refresh merged main into the branch, whose commits are not amendments). Returns the updated
    promotion record and the new amendment; raises ValueError with the reason the head is refused.
    """
    number = record.get("pr")
    head = pr.get("head") or {}
    head_ref, head_sha = str(head.get("ref", "")), head.get("sha", "")
    if pr.get("merged") or pr.get("state") != "open":
        raise ValueError(f"promotion PR #{number} is not open")
    if (pr.get("base") or {}).get("ref") != MAIN_BRANCH or not head_ref.startswith(PROMOTE_BRANCH_PREFIX) \
            or head_ref != record.get("branch", head_ref):
        raise ValueError(f"#{number} is not the promotion PR from {record.get('branch') or PROMOTE_BRANCH_PREFIX + '*'} "
                         f"into {MAIN_BRANCH}")
    lkg_sha = record.get("lkgSha") or record.get("expectedHeadSha", "")
    previous = record.get("expectedHeadSha") or lkg_sha
    if not head_sha or head_sha == previous:
        raise ValueError(f"head {head_sha} is already the accepted head; push the amendment commits first")
    status, behind = comparison.get("status"), int(comparison.get("behind_by") or 0)
    if status not in ("ahead", "identical") or behind:
        raise ValueError(f"head {head_sha} does not build on LKG {lkg_sha} (compare: {status}, {behind} behind); "
                         "amendments must be new commits on top of the cut")
    accepted = {c.get("sha") for a in record.get("amendments") or [] for c in a.get("commits") or []}
    commits = []
    for c in (since if since is not None else comparison).get("commits") or []:
        if c.get("sha") in accepted:
            continue
        detail = c.get("commit") or {}
        commits.append({"sha": c.get("sha", ""), "title": ((detail.get("message") or "").splitlines() or [""])[0],
                        "author": (c.get("author") or {}).get("login") or (detail.get("author") or {}).get("name", "")})
    at = utc_iso(now)
    amendment = {"at": at, "actor": actor, "reason": reason, "fromSha": previous, "toSha": head_sha,
                 "commits": commits}
    return _with_amendment(record, amendment), amendment


def _with_amendment(record, amendment):
    rec = {k: v for k, v in record.items() if k not in ("stopReason", "reminded", "escalated", "validationRequestedFor",
                                                       "validationRequests", "validationRequestedAt",
                                                       "validationEscalatedFor", "refreshStopped")}
    # A head-mismatch stop is what an amendment resolves, so monitoring resumes on the accepted head; the review and
    # validation-request clocks restart with it, and so does the monitor's refresh with main (a stopped refresh waits
    # for an owner's resolution).
    rec.update(expectedHeadSha=amendment["toSha"], amendedAt=amendment["at"],
               amendments=list(record.get("amendments") or []) + [amendment], state="open")
    return rec


REFRESH_ACTOR = "promotion-monitor"
REFRESH_REASON = "refresh with main"


def refresh(record, from_sha, to_sha, title, now):
    """The monitor's automatic amendment after it merged main into the promotion branch: like `/promotion amend`,
    approvals and runs from before it no longer count."""
    amendment = {"at": utc_iso(now), "actor": REFRESH_ACTOR, "reason": REFRESH_REASON, "fromSha": from_sha,
                 "toSha": to_sha, "commits": [{"sha": to_sha, "title": title, "author": REFRESH_ACTOR}]}
    return _with_amendment(record, amendment), amendment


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
