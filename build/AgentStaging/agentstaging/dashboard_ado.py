"""Azure DevOps staging dashboard (WI-55): renders the live snapshot from `dashboard_live` into Markdown widgets.

`render_sections` and the schedule helpers are pure and unit tested. `publish` replaces the dashboard's widget list in
one eTag-checked call: managed Markdown widgets are matched by name and updated in place, every other widget is
dropped, and the dashboard is renamed to DASHBOARD_NAME. Run it with `python -m agentstaging dashboard-publish` (the
WinUI-Staging-Dashboard pipeline does this on a schedule).
"""

import re
from datetime import datetime, timedelta, timezone
from pathlib import Path
from urllib.parse import quote

from . import STAGING_BRANCH

TITLE = "WinUI agentic signoff staging pipeline"
DASHBOARD_NAME = "WinUI agentic signoff staging"  # Azure DevOps allows at most 32 characters; TITLE heads the page
IST = timezone(timedelta(hours=5, minutes=30))
MARKDOWN = "ms.vss-dashboards-web.Microsoft.VisualStudioOnline.Dashboards.MarkdownWidget"
PREFIX = "agentstaging:"
ICON = {"pass": "🟢", "fail": "🔴", "running": "🔵", "cancelled": "⚪", "skipped": "⚫", "pending": "⚪", "warn": "🟡",
        "ok": "🟢", "bad": "🔴", "run": "🔵", "idle": "⚪", "-": "▫️", "info": "🔵", "test": "🔴", "build": "🟤",
        "infra": "🟣", "plan": "🟣"}
# Sections laid out side by side per band (section, columnSpan); band heights fit the tallest section's content.
BANDS = [
    [("status", 10)], [("pipeline", 10)], [("planned", 4), ("runs", 6)], [("prs", 10)],
    [("trend", 4), ("promotion", 6)], [("incidents", 5), ("notifications", 5)], [("overrides", 10)], [("pools", 10)],
]
LAYOUT = [(name, 0, 0, columns, 0) for band in BANDS for name, columns in band]  # section names; see layout()
CELL_PX, GAP_PX, PAD_PX, CHAR_PX = 160, 10, 24, 6.6  # Azure DevOps grid cell, gap, widget padding, average glyph
COLUMNS = [("waiting-on-review", "Waiting on review"), ("waiting-on-author", "Waiting on author"),
           ("merged-in-staging", "Merged in staging"), ("in-lkg", "Part of LKG"), ("promoted", "Promoted to main")]
# Pipelines whose cron schedules the "Planned" section lists.
SCHEDULED = {"validation": "WinUI-Staging-Validation.yml", "sync": "WinUI-Staging-SyncMain.yml",
             "promotion": "WinUI-Staging-Promotion.yml"}
HEADLINE = {
    "stalled": "validation is paused after {failures} consecutive failures; scheduled runs skip until `/staging resume`",
    "frozen": "intake is limited to fix and revert PRs until a validation run passes",
    "failing": "the last validation run failed",
    "running": "a validation run is in progress",
    "healthy": "the last validation run passed",
    "kill-switch": "the kill switch is on; intake and automation are stopped until `/staging kill-switch off`",
}


# ------------------------------------------------------------------ formatting

def _dt(text):
    try:
        return datetime.fromisoformat(str(text).replace("Z", "+00:00")) if text else None
    except ValueError:
        return None


def _when(value):
    value = _dt(value) if not isinstance(value, datetime) else value
    return value.astimezone(IST).strftime("%a %d %b %H:%M") if value else "-"


def _ago(text, now):
    value = _dt(text)
    if not value:
        return ""
    minutes = int((now - value).total_seconds() // 60)
    return f"{minutes} min ago" if minutes < 60 else f"{minutes // 60} h ago" if minutes < 48 * 60 \
        else f"{minutes // 1440} d ago"


def _md(text, limit=None):
    """Plain text for a Markdown cell: no table breaks, HTML or emphasis markers."""
    text = " ".join(str(text or "").split())
    if limit and len(text) > limit:
        text = text[:limit - 1] + "…"
    for ch in "\\|<>*_`[]":
        text = text.replace(ch, "\\" + ch)
    return text


def _link(text, url):
    return f"[{_md(text)}]({url})" if url else _md(text)


def _table(headers, rows):
    out = ["| " + " | ".join(headers) + " |", "|" + "---|" * len(headers)]
    out += ["| " + " | ".join(str(c) for c in row) + " |" for row in rows]
    return "\n".join(out)


def _short(sha):
    return (sha or "")[:8]


def _commit(sha, github):
    return f"[`{_short(sha)}`]({github}/commit/{sha})" if sha and github else f"`{_short(sha)}`" if sha else "-"


def _status_tone(status):
    return {"healthy": "ok", "running": "run", "failing": "warn", "frozen": "warn", "stalled": "bad",
            "kill-switch": "bad"}.get(status, "idle")


# ------------------------------------------------------------------ schedules

def read_crons(build_dir):
    """Cron strings of the scheduled staging pipelines, read from their YAML files."""
    out = {}
    for key, name in SCHEDULED.items():
        path = Path(build_dir) / name
        text = path.read_text(encoding="utf-8-sig") if path.exists() else ""
        out[key] = re.findall(r"^\s*-\s*cron:\s*'([^']+)'", text, re.M)
    return out


def _field(spec, low, high):
    values = set()
    for part in spec.split(","):
        step = 1
        if "/" in part:
            part, step = part.split("/")
            step = int(step)
        if part == "*":
            start, end = low, high
        elif "-" in part:
            start, end = (int(x) for x in part.split("-"))
        else:
            start = end = int(part)
        values.update(range(start, end + 1, step))
    return values


def next_times(cron, now, count=4, horizon_days=8):
    """Next UTC times for a 5-field cron (minute hour day-of-month month day-of-week; lists, ranges, steps)."""
    minute, hour, dom, month, dow = cron.split()
    minutes, hours = _field(minute, 0, 59), _field(hour, 0, 23)
    doms, months = _field(dom, 1, 31), _field(month, 1, 12)
    dows = {d % 7 for d in _field(dow, 0, 7)}  # cron Sunday is 0 or 7
    out = []
    day = now.astimezone(timezone.utc).replace(hour=0, minute=0, second=0, microsecond=0)
    for _ in range(horizon_days):
        if day.day in doms and day.month in months and (day.weekday() + 1) % 7 in dows:
            for h in sorted(hours):
                for m in sorted(minutes):
                    at = day.replace(hour=h, minute=m)
                    if at > now:
                        out.append(at)
                        if len(out) == count:
                            return out
        day += timedelta(days=1)
    return out


# ------------------------------------------------------------------ derived views

def incidents(snapshot):
    """Incidents from the validation runs: runs, first/last seen, state and recovery runs (newest first)."""
    validated = [r for r in snapshot["runs"] if r["outcome"] in ("pass", "fail")]
    found = {}
    for run in reversed(validated):
        if not run.get("incident"):
            continue
        inc = found.setdefault(run["incident"], {"id": run["incident"], "runs": [], "type": run["failureType"] or "test",
                                                 "first": run["queuedAt"]})
        inc["runs"].append(run)
        inc["last"] = run["queuedAt"]
    for inc in found.values():
        later_pass = any(r["outcome"] == "pass" and r["queuedAt"] > inc["last"] for r in validated)
        inc["state"] = "resolved" if later_pass else "open" if validated and validated[0].get("incident") == inc["id"] \
            else "superseded"
        inc["recovery"] = [r for r in snapshot.get("recovery", []) if r.get("incident") == inc["id"]]
    return sorted(found.values(), key=lambda i: i["last"], reverse=True)


def notifications(snapshot):
    items = []
    for r in snapshot["runs"]:
        if r["outcome"] == "pass":
            items.append((r["finishedAt"], "pass", f"Validation run {r['id']} passed", r["url"]))
        elif r["outcome"] == "fail":
            kind = r["failureType"] or "test"
            items.append((r["finishedAt"], "infra" if kind in ("infra", "plan") else "fail",
                          f"Validation run {r['id']} failed ({kind})" + (f": {r['incident']}" if r["incident"] else ""),
                          r["url"]))
            if r.get("stalled"):
                items.append((r["finishedAt"], "fail", f"Staging stalled after {r.get('consecutiveFailures')} failures",
                              r["url"]))
        elif r["outcome"] == "cancelled":
            items.append((r["finishedAt"], "warn", f"Validation run {r['id']} cancelled", r["url"]))
    for tag in snapshot["lkg"].get("history", []):
        items.append((tag["createdAt"], "pass", f"LKG tagged {tag['tag']} ({_short(tag['sha'])})", ""))
    for cut in snapshot.get("promotionCuts", []):
        if cut.get("status") != "completed":
            continue
        ok = cut.get("result") == "succeeded"
        text = f"Promotion PR cut ({cut.get('reason')})" if cut.get("cut") and ok else \
            f"Promotion cut failed ({cut.get('reason')})" if cut.get("cut") else \
            f"Promotion skipped: {cut.get('reason') or cut.get('result')}"
        items.append((cut["queuedAt"], "info" if cut.get("cut") and ok else "fail" if cut.get("cut") else "warn", text,
                      cut.get("url")))
    names = {"culprit": "Culprit search", "probe": "Probe", "revert": "Revert", "sync": "Sync from main"}
    for r in snapshot.get("recovery", []):
        tone = "info" if r["status"] != "completed" else "pass" if r["result"] == "succeeded" else "fail"
        detail = f" ({r['incident']}{', ' + _short(r['sha']) if r.get('sha') else ''})" if r.get("incident") else ""
        items.append((r["queuedAt"], tone, f"{names.get(r['pipeline'], r['pipeline'])} {r['id']} "
                                           f"{r['result'] if r['status'] == 'completed' else r['status']}{detail}",
                      r["url"]))
    for o in snapshot.get("overrides", []):
        items.append((o["at"], "info", f"{o['actor']}: {o['command']}", o["url"]))
    for p in snapshot.get("reverts", []):
        items.append((p["createdAt"], "warn", f"Revert PR #{p['number']} opened by {p['author']}", p["url"]))
    return sorted((i for i in items if i[0]), key=lambda i: i[0], reverse=True)


def actions(snapshot, links):
    """Calls to action for the operators, most urgent first: (what, how)."""
    out = []
    status, frozen = snapshot["status"], snapshot.get("frozen")
    board, runs = snapshot.get("prBoard", {}), snapshot["runs"]
    issue = links.get("trackingIssue")
    on_issue = f"comment on {_link('the tracking issue', issue)}" if issue else "comment on the tracking issue"
    open_reverts = [p for p in snapshot.get("reverts", []) if p["state"] == "OPEN"]
    open_incs = [i for i in incidents(snapshot) if i["state"] == "open"]
    last = next((r for r in runs if r["outcome"] in ("pass", "fail")), None)
    for p in open_reverts:
        out.append((f"Sign off revert PR {_link('#' + str(p['number']), p['url'])}",
                    "Review and approve it on GitHub; the merge queue lands it while staging is frozen."))
    if status == "stalled":
        when = "after the revert merges" if open_reverts else "once the cause is fixed or reverted"
        out.append(("Resume validation " + when,
                    f"{on_issue}: `/staging resume <reason>`, then `/staging run-now <reason>` to validate right away."))
    if open_incs and not open_reverts:
        inc = open_incs[0]
        out.append((f"Remove the failure behind {inc['id']}",
                    f"Land a fix PR labelled `staging-fix`, or {on_issue}: `/approve-revert {inc['id']} <reason>` "
                    "(needs a confirmed culprit) or `/staging rollback <reason>`."))
    if last and last["outcome"] == "fail" and last["failureType"] in ("infra", "plan") and status != "stalled":
        out.append((f"Infrastructure failure in run {_link(last['id'], last['url'])}",
                    "Open the run ▸ Rerun failed jobs, or fix the pool/feed problem and `/staging run-now <reason>`."))
    promo = next((p for p in snapshot.get("promotions", []) if p["state"] == "OPEN"), None)
    if promo:
        out.append((f"Approve promotion PR {_link('#' + str(promo['number']), promo['url'])}",
                    "Two area experts approve it on GitHub; the Promotion Monitor merges it once WinUI-GitHub-PR is "
                    "green."))
    review = [p for p in board.get("waiting-on-review", []) if "revert" not in p.get("labels", [])]
    if review:
        out.append((f"Review {len(review)} staging PR(s): "
                    + ", ".join(_link('#' + str(p['number']), p['url']) for p in review[:6]),
                    "Approve on GitHub (sign-off is required for every staging PR)"
                    + ("; intake only merges `staging-fix` and `revert` PRs while frozen." if frozen else ".")))
    author = board.get("waiting-on-author", [])
    if author:
        out.append((f"{len(author)} PR(s) wait on their author: "
                    + ", ".join(_link('#' + str(p['number']), p['url']) for p in author[:6]),
                    "Authors resolve review threads, failing checks or draft state."))
    if frozen is None:
        out.append(("The frozen flag could not be read", "Check the `STAGING_FROZEN` Actions variable and the token."))
    if snapshot.get("errors"):
        out.append(("Some dashboard data is missing", _md("; ".join(snapshot["errors"]), 300)))
    return out


def planned(snapshot, crons, now, links):
    """Upcoming scheduled runs with what each will do, soonest first: (when, pipeline, expectation)."""
    status, frozen = snapshot["status"], snapshot.get("frozen")
    # Only a run whose Finish recorded a result marks its head as validated; a run that failed in Plan recorded
    # nothing, so the planner tries that head again.
    validated = next((r for r in snapshot["runs"] if r.get("stages", {}).get("finish") in ("pass", "fail")), None)
    recorded = snapshot.get("recorded")
    if recorded is not None:  # the planner's own record of the last validated head
        validated = {"sha": recorded.get("lastValidatedSha", "")}
    head = snapshot["lkg"].get("head", "")
    latest = snapshot["lkg"].get("latest")
    open_promo = next((p for p in snapshot.get("promotions", []) if p["state"] == "OPEN"), None)
    rows = []
    recorded = recorded or {}
    # Same precedence as the planners: validation checks the kill switch, then the stall, then the head
    # (controller.should_run); the cut checks a promotion pause before the freeze (promotion.should_cut).
    kill = status == "kill-switch" or bool(recorded.get("killSwitch"))
    for cron in crons.get("validation", []):
        for at in next_times(cron, now, 4):
            expect = "⛔ skips: kill switch is on until `/staging kill-switch off`" if kill else \
                "⏸️ skips: stalled until `/staging resume`" if status == "stalled" else \
                "⏭️ skips: head already validated" if validated and validated["sha"] == head else \
                f"▶️ validates head {_commit(head, links.get('github'))}"
            rows.append((at, "Staging validation (build + BVT)", expect))
    for cron in crons.get("sync", []):
        for at in next_times(cron, now, 1):
            rows.append((at, "Sync from main", "⏸️ skips: staging is frozen" if frozen else
                         "▶️ merges main into staging if main moved"))
    tag = (latest or {}).get("tag", "")
    already_cut = any(c.get("cut") and tag and tag in (c.get("reason") or "") for c in snapshot.get("promotionCuts", []))
    for cron in crons.get("promotion", []):
        for at in next_times(cron, now, 2):
            expect = "⏸️ skips: promotion paused until `/promotion resume`" if recorded.get("promotionPaused") else \
                "⏸️ skips: staging is frozen" if frozen else \
                f"⏭️ skips: promotion PR #{open_promo['number']} is open" if open_promo else \
                "⏭️ skips: no LKG yet" if not latest else \
                f"⏭️ skips: {_md(tag)} was already cut; needs a newer LKG" if already_cut else \
                f"▶️ opens a promotion PR from {_md(tag)}"
            rows.append((at, "Promotion to main (cut)", expect))
    return sorted(rows, key=lambda r: r[0])


# ------------------------------------------------------------------ sections

def _grid(cells, rows, columns):
    """A Markdown table drawn as a diagram: `cells[(row, column)]` text, empty elsewhere; row 0 is the header."""
    lines = []
    for r in range(rows):
        lines.append("| " + " | ".join(cells.get((r, c), " ") for c in range(columns)) + " |")
        if r == 0:
            lines.append("|" + ":---:|" * columns)
    return "\n".join(lines)


def _pipeline(snapshot, now):
    runs, lkg, board = snapshot["runs"], snapshot["lkg"], snapshot.get("prBoard", {})
    latest, status, frozen = lkg.get("latest"), snapshot["status"], snapshot.get("frozen")
    last = next((r for r in runs if r["outcome"] in ("pass", "fail", "running")), None) or {"stages": {}}
    stages = last.get("stages", {})
    tone = {"pass": "ok", "fail": "bad", "running": "run", "cancelled": "warn", "pending": "idle"}
    recent = {k: next((r for r in snapshot.get("recovery", []) if r["pipeline"] == k), None)
              for k in ("sync", "culprit", "probe", "revert")}
    promotions = snapshot.get("promotions", [])
    open_promo = next((p for p in promotions if p["state"] == "OPEN"), None)
    merged = [p for p in promotions if p["state"] == "MERGED"]
    last_cut = next((c for c in snapshot.get("promotionCuts", []) if c.get("status") == "completed"), None)
    open_reverts = [p for p in snapshot.get("reverts", []) if p["state"] == "OPEN"]
    lkg_age = (now - _dt(latest["createdAt"])).total_seconds() / 86400 if latest else 99
    waiting = len(board.get("waiting-on-review", [])) + len(board.get("waiting-on-author", []))

    def rec(r):
        if not r:
            return "idle", "no recent run"
        state = "run" if r["status"] != "completed" else "ok" if r["result"] == "succeeded" else "bad"
        return state, f"{r['result'] or r['status']} {_ago(r['queuedAt'], now)}"

    intake = {True: ("warn", "fix/revert only"), False: ("ok", "open")}.get(frozen, ("warn", "state unknown"))
    # Node columns 0-8 map to table columns 0, 2, ..., 16; odd table columns hold the horizontal arrows.
    nodes = {
        (0, 0): ("Agent PRs", "run" if waiting else "idle", f"{waiting} open"),
        (0, 1): ("Review + sign-off", "warn" if board.get("waiting-on-author") else "ok",
                 f"{len(board.get('waiting-on-review', []))} review · {len(board.get('waiting-on-author', []))} author"),
        (0, 2): ("Merge queue", *intake),
        (0, 3): ("Staging branch", _status_tone(status), f"{latest.get('commitsSince', 0) if latest else '?'} since LKG"),
        (0, 4): ("Plan (every 6 h)", "bad" if status == "stalled" else "ok", "stalled" if status == "stalled"
                 else "scheduled"),
        (0, 5): ("Build x64+arm64", tone.get(stages.get("build"), "idle"), stages.get("build", "-")),
        (0, 6): ("BVT (x64)", tone.get(stages.get("bvt"), "idle"), stages.get("bvt", "-")),
        (0, 7): ("Change tests", tone.get(stages.get("changeTests"), "idle"), stages.get("changeTests", "-")),
        (0, 8): ("Finish + classify", tone.get(last.get("outcome"), "idle"),
                 f"fail ({last['failureType'] or 'test'})" if last.get("outcome") == "fail" else last.get("outcome", "-")),
        (1, 3): ("Sync main 03:00", *rec(recent["sync"])),
        (1, 5): ("main (true merge)", "ok" if merged else "idle", "promoted" if merged else "not yet promoted"),
        (1, 7): ("Promotion PR", "run" if open_promo else "bad" if last_cut and last_cut.get("result") == "failed"
                 else "idle", f"#{open_promo['number']} open" if open_promo else (last_cut or {}).get("reason") or "-"),
        (1, 8): ("LKG tag", "ok" if lkg_age <= 2 else "warn", _ago(latest["createdAt"], now) if latest else "none"),
        (2, 2): ("Revert PR", "warn" if open_reverts else "idle", f"#{open_reverts[0]['number']} open" if open_reverts
                 else "-"),
        (2, 4): ("Probes", *rec(recent["probe"])),
        (2, 6): ("Culprit search", *rec(recent["culprit"])),
        (2, 8): ("Freeze + notify", "bad" if frozen else "warn" if frozen is None else "idle",
                 "frozen" if frozen else "unknown" if frozen is None else "-"),
    }
    cells = {}
    for (lane, col), (name, state, detail) in nodes.items():
        row = lane * 3
        cells[(row, 2 * col)] = f"{ICON[state]} **{_md(name)}**"
        cells[(row + 1, 2 * col)] = _md(detail, 26)
    for c in range(8):
        cells[(0, 2 * c + 1)] = "➜"
    # Middle lane (row 3): Sync(6) ⬅ main(10) ⬅ Promotion(14) ⬅ LKG(16). Bottom lane (row 6): Revert(4) ⬅ Probes(8)
    # ⬅ Culprit(12) ⬅ Freeze(16). Rows 2 and 5 connect the lanes vertically.
    for col in (7, 8, 9, 11, 12, 13, 15):
        cells[(3, col)] = "⬅"
    for col in (5, 6, 7, 9, 10, 11, 13, 14, 15):
        cells[(6, col)] = "⬅"
    cells[(2, 6)] = "⬆ sync merges"
    cells[(2, 16)] = "⬇ green run"
    cells[(5, 4)] = "⬆ revert lands"
    cells[(5, 16)] = "⬇ red run (from Finish)"
    return "\n".join([
        "### Staging pipeline",
        "Top lane: intake and validation (stages show the latest run). Middle lane: LKG and promotion to main. "
        "Bottom lane: failure recovery.",
        _grid(cells, 8, 17),
        "", "🟢 ok · 🔴 failed · 🟡 needs attention · 🔵 running · ⚪ idle"])


def render_sections(snapshot, links, crons=None):
    """Markdown for each managed widget. `links`: validationRuns, pipelines, trackingIssue, docs, prs, github,
    prSearch (URLs); `crons`: from read_crons for the Planned section."""
    now = _dt(snapshot["generatedAt"]) or datetime.now(timezone.utc)
    runs, lkg = snapshot["runs"], snapshot["lkg"]
    latest = lkg.get("latest")
    board = snapshot.get("prBoard", {})
    github = links.get("github", "")
    status = snapshot["status"]
    validated = [r for r in runs if r["outcome"] in ("pass", "fail")]
    last = validated[0] if validated else None
    promotions = snapshot.get("promotions", [])
    incs = incidents(snapshot)
    reverts = snapshot.get("reverts", [])
    pools = snapshot.get("pools", [])
    sections = {}

    # --- status and calls to action
    plan = crons and planned(snapshot, crons, now, links)
    next_validation = next((p for p in plan or [] if p[1].startswith("Staging validation")), None)
    failures = (last or {}).get("consecutiveFailures") or 3
    todo = actions(snapshot, links)
    facts = [
        f"**Head** {_commit(lkg.get('head'), github)}",
        f"**LKG** {_md(latest['tag'].replace('staging-lkg/', ''))} ({_commit(latest['sha'], github)}, "
        f"{_ago(latest['createdAt'], now)})" if latest else "**LKG** none",
        f"**Last run** {_link(last['id'], last['url'])} {last['outcome']} {_ago(last['finishedAt'], now)}" if last
        else "**Last run** none",
        f"**Next run** {_when(next_validation[0])} IST" if next_validation else "",
        f"**Intake** " + {True: "frozen (fix/revert only)", False: "open"}.get(snapshot.get("frozen"), "unknown"),
        "**State** recorded" if snapshot.get("recorded") is not None else "**State** inferred from runs",
    ]
    waiting = [o for o in snapshot.get("overrides", []) if o.get("state") in ("pending", "unconfirmed", "denied",
                                                                              "error", "not handled", "queued",
                                                                              "failed", "skipped")
               and (now - (_dt(o["at"]) or now)).total_seconds() < 86400]
    requests = ["**Requests:** " + " · ".join(
        f"{_link(o['command'], o['url'])} by {_md(o['actor'])} {_ago(o['at'], now)}: **{o['state']}**"
        for o in waiting[:4]) + " (the Promotion Monitor applies commands every 10 minutes)"] if waiting else []
    sections["status"] = "\n".join(
        [f"# {TITLE}", f"## {ICON[_status_tone(status)]} Staging is {status.upper()}: "
         f"{HEADLINE.get(status, '').format(failures=failures)}",
         " · ".join(f for f in facts if f)] + requests + ["", "### Action needed" if todo else "### ✅ No action needed"]
        + ([_table(["#", "What", "How"], [[i + 1, what, how] for i, (what, how) in enumerate(todo)])] if todo else [])
        + ["", f"Updated {_when(now)} IST, every 30 minutes"
           + "".join(f" · {_link(name, url)}" for name, url in (("Pipelines", links.get("pipelines")),
                                                                ("Tracking issue", links.get("trackingIssue")),
                                                                ("Docs", links.get("docs"))) if url)])

    sections["pipeline"] = _pipeline(snapshot, now)

    # --- planned runs
    sections["planned"] = "### Planned runs\n" + (_table(
        ["When (IST)", "Pipeline", "Expected"],
        [[_when(at), what, expect] for at, what, expect in plan[:10]]) if plan else "No schedule information.") + \
        "\n\nValidation every 6 hours, sync from main daily at 03:00, promotion cut on weekdays at 08:00 (IST)."

    # --- recent runs
    def pill(value):
        return f"{ICON.get(value, '▫️')} {value}"

    run_rows = [[_link(r["id"], r["url"]), _when(r["queuedAt"]), _commit(r["sha"], github),
                 pill(r["stages"].get("build", "-")), pill(r["stages"].get("bvt", "-")),
                 pill(r["stages"].get("changeTests", "-")), pill(r["infra"]),
                 f"{ICON[r['failureType'] or 'test']} fail ({r['failureType'] or 'test'})" if r["outcome"] == "fail"
                 else pill(r["outcome"]), f"{r['minutes'] // 60}h {r['minutes'] % 60:02d}m", _md(r["incident"]) or "-"]
                for r in runs[:12]]
    sections["runs"] = "\n".join([
        "### Recent validation runs",
        _table(["Run", "Queued (IST)", "Commit", "Build", "BVT", "Change tests", "Infra", "Result", "Time", "Incident"],
               run_rows or [["none"] + [""] * 9]),
        "", f"{snapshot.get('skippedRuns', 0)} scheduled runs in 30 days skipped without building (head already "
            f"validated, lock held or stalled). Retry failed jobs from the run page."])

    # --- PR board with filters
    rows, depth = [], 10
    for i in range(min(depth, max((len(board.get(k, [])) for k, _ in COLUMNS), default=0))):
        row = []
        for key, _ in COLUMNS:
            prs = board.get(key, [])
            if i < len(prs):
                pr = prs[i]
                flags = []
                if pr["state"] == "OPEN":
                    flags += ["draft"] if pr.get("isDraft") else []
                    flags += ["changes requested"] if pr.get("reviewDecision") == "CHANGES_REQUESTED" else []
                    flags += [f"{pr['unresolvedThreads']} threads"] if pr.get("unresolvedThreads") else []
                    flags += ["checks failing"] if pr.get("checks") in ("FAILURE", "ERROR") else []
                row.append(f"{_link('#' + str(pr['number']), pr['url'])} {_md(pr['title'], 48)} "
                           f"({_md(pr['author'])}, {_ago(pr.get('mergedAt') or pr['updatedAt'], now)}"
                           f"{', ' + ', '.join(flags) if flags else ''})")
            else:
                row.append("")
        rows.append(row)
    more = [f"+{len(board.get(k, [])) - depth} more" if len(board.get(k, [])) > depth else "" for k, _ in COLUMNS]
    if any(more):
        rows.append(more)
    search = links.get("prSearch", "")
    authors = {}
    for key, _ in COLUMNS:
        for pr in board.get(key, []):
            authors[pr["author"]] = authors.get(pr["author"], 0) + 1
    filters = []
    if search:
        filters.append("**Filter:** " + " · ".join(
            [_link("open", search + quote(" is:open")), _link("waiting on review", search + quote(" is:open -is:draft")),
             _link("merged", search + quote(" is:merged")), _link("reverts", search + quote(" label:revert")),
             _link("staging-fix", search + quote(" label:staging-fix"))]))
        filters.append("**By author:** " + " · ".join(
            _link(f"{a} ({n})", search + quote(f" author:{a}")) for a, n in sorted(authors.items(), key=lambda x: -x[1])))
        filters.append(f"**By title, author or PR id:** {_link('search staging PRs', search)} (add words, "
                       "`author:<login>` or a number to the GitHub search box)")
    sections["prs"] = "### Pull requests into staging (last 30 days)\n" + "\n\n".join(filters) + "\n\n" + _table(
        [f"{label} ({len(board.get(key, []))})" for key, label in COLUMNS], rows or [["none"] + [""] * 4])

    # --- trend and LKG history
    days = snapshot.get("trend", [])
    strip = "".join("🟢" if d["last"] == "pass" else "🔴" if d["last"] == "fail" else "▫️" for d in days)
    weeks = []
    for start in range(0, len(days), 7):
        chunk = days[start:start + 7]
        built = sum(d["pass"] + d["test"] + d["build"] + d["infra"] for d in chunk)
        weeks.append([f"{chunk[0]['date'][5:]} – {chunk[-1]['date'][5:]}", built, sum(d["pass"] for d in chunk),
                      sum(d["test"] for d in chunk), sum(d["build"] for d in chunk), sum(d["infra"] for d in chunk),
                      sum(d["cancelled"] for d in chunk),
                      f"{round(100 * sum(d['pass'] for d in chunk) / built)}%" if built else "-"])
    sections["trend"] = "\n".join([
        "### Staging trend (30 days)", f"Daily result (oldest → today): {strip}", "",
        _table(["Week", "Runs", "Pass", "Test", "Build", "Infra", "Cancelled", "Pass rate"], weeks[::-1]),
        "", "**LKG history**",
        _table(["Tag", "Commit", "Created (IST)"],
               [[_md(t["tag"]), _commit(t["sha"], github), _when(t["createdAt"])] for t in lkg.get("history", [])[:6]]
               or [["none", "", ""]])])

    # --- promotion
    cut_rows = []
    for c in snapshot.get("promotionCuts", [])[:6]:
        outcome = "🔵 running" if c.get("status") != "completed" else "🟢 PR cut" if c.get("cut") and \
            c.get("result") == "succeeded" else "🔴 cut failed" if c.get("cut") else "⚪ skipped"
        cut_rows.append([_link(c["id"], c.get("url")), _when(c["queuedAt"]), outcome,
                         _md(c.get("reason") or c.get("result"), 60)])
    sections["promotion"] = "\n".join([
        "### Promotion to main",
        _table(["PR", "Title", "State", "Opened (IST)", "Merged (IST)"],
               [[_link("#" + str(p["number"]), p["url"]), _md(p["title"], 40), p["state"].lower(), _when(p["createdAt"]),
                 _when(p.get("mergedAt"))] for p in promotions[:5]] or [["none", "", "", "", ""]]),
        "", "**Daily cuts**", _table(["Run", "When (IST)", "Outcome", "Reason"], cut_rows or [["none", "", "", ""]])])

    # --- incidents and recovery
    sections["incidents"] = "\n".join([
        "### Incidents, recovery and reverts",
        _table(["Incident", "State", "Type", "Runs", "First (IST)", "Last (IST)", "Recovery runs"],
               [[_md(i["id"]), f"{ICON['bad' if i['state'] == 'open' else 'ok' if i['state'] == 'resolved' else 'idle']} "
                 f"{i['state']}", i["type"], len(i["runs"]), _when(i["first"]), _when(i["last"]), len(i["recovery"])]
                for i in incs[:6]] or [["none", "", "", "", "", "", ""]]),
        "", "**Culprit search, probes, reverts and syncs**",
        _table(["Pipeline", "Run", "Queued (IST)", "Result", "Incident", "Commit"],
               [[r["pipeline"], _link(r["id"], r["url"]), _when(r["queuedAt"]),
                 pill("running" if r["status"] != "completed" else "pass" if r["result"] == "succeeded" else "fail"),
                 _md(r.get("incident")) or "-", _commit(r.get("sha"), github)]
                for r in snapshot.get("recovery", [])[:8]] or [["none", "", "", "", "", ""]]),
        "", "**Revert PRs**",
        _table(["PR", "Title", "State", "Opened (IST)"],
               [[_link("#" + str(p["number"]), p["url"]), _md(p["title"], 60), p["state"].lower(), _when(p["createdAt"])]
                for p in reverts[:5]] or [["none", "", "", ""]])])

    sections["notifications"] = "### Notifications\n" + _table(
        ["When (IST)", "", "Event"],
        [[_when(at), ICON.get(kind, "▫️"), _link(text, url) if url else _md(text)]
         for at, kind, text, url in notifications(snapshot)[:20]] or [["none", "", ""]])

    issue = links.get("trackingIssue")
    where = f"comment on {_link('the tracking issue', issue)}" if issue else "comment on the tracking issue"
    failed = next((r for r in runs if r["outcome"] in ("fail", "cancelled")), None)
    open_incs = [i for i in incs if i["state"] == "open"]
    sections["overrides"] = "\n".join([
        "### Overrides",
        f"Slash commands: {where}; the Promotion Monitor applies them within about 10 minutes after checking your "
        "role. Every command needs a reason and is audited.",
        _table(["Situation", "Action"], [
            ["Pipeline stalled", "`/staging resume <reason>`"],
            ["Run validation now",
             f"`/staging run-now <reason>` or {_link('run the Validation pipeline', links.get('validationRuns'))}"],
            ["Retry a failed stage", _link(f"open run {failed['id']} ▸ Rerun failed jobs", failed["url"]) if failed
             else "open the failed run ▸ Rerun failed jobs"],
            ["Revert a confirmed culprit", f"`/approve-revert {open_incs[0]['id'] if open_incs else '<incident>'} "
                                           "<reason>`"],
            ["Roll back to the LKG", "`/staging rollback <reason>`"],
            ["Freeze / unfreeze intake", "`/staging freeze <reason>` · `/staging unfreeze <reason>`"],
            ["Promote now / resume promotion", "`/promotion promote <reason>` · `/promotion resume <reason>`"],
            ["Accept review fixes pushed to the promotion PR", "`/promotion amend <reason>` on the promotion PR"],
            ["Emergency stop", "`/staging kill-switch on <reason>` (off to release)"],
        ]),
        "", "**Recent overrides**",
        _table(["When (IST)", "Who", "Command", "State"],
               [[_when(o["at"]), _md(o["actor"]), _link(o["command"], o["url"]), o.get("state", "unconfirmed")]
                for o in snapshot.get("overrides", [])[:6]]
               or [["⚠️ unavailable: the tracking issue comments could not be read"
                    if snapshot.get("overridesUnavailable") else "none", "", "", ""]])])

    sections["pools"] = "### Machine pools\n" + _table(
        ["Pool", "Online", "Busy", "Idle", "Offline", "Busy %", "Staging jobs"],
        [[_md(p["name"]) + (" (hosted)" if p.get("hosted") else ""), p["online"], p["busy"], p["idle"], p["offline"],
          f"{p['utilization']}%", f"{p['stagingJobs']['running']} running, {p['stagingJobs']['waiting']} waiting"]
         for p in pools] or [["no data", "", "", "", "", "", ""]]) + \
        "\n\nPools used by the latest validation run. Elastic pools keep deprovisioned machines as offline."
    return sections


# ------------------------------------------------------------------ publishing

_LINK = re.compile(r"\[([^\]]*)\]\([^)]*\)")


def _visible(text):
    """Rendered text of a Markdown fragment (link targets, code ticks, emphasis and escapes removed)."""
    return re.sub(r"\\(.)", r"\1", _LINK.sub(r"\1", text)).replace("**", "").replace("`", "").strip()


def estimate_height(markdown, columns):
    """Approximate rendered height in pixels of a Markdown widget `columns` grid cells wide. Tables size their
    columns by content, so each column gets a share of the width proportional to its longest cell."""
    width = columns * CELL_PX + (columns - 1) * GAP_PX - PAD_PX
    per_line = max(width / CHAR_PX, 10)
    height, table = PAD_PX, []

    def flush():
        nonlocal height
        if not table:
            return
        cells = [[_visible(c) for c in row.strip().strip("|").split("|")] for row in table]
        count = max(len(r) for r in cells)
        longest = [max((len(r[i]) if i < len(r) else 0) for r in cells) for i in range(count)]
        weights = [min(max(n, 4), 60) for n in longest]
        shares = [max(per_line * w / sum(weights), 3) for w in weights]
        for row in cells:
            lines = max(-(-len(cell) // int(shares[i])) if cell else 1 for i, cell in enumerate(row))
            height += 8 + 19 * lines
        table.clear()

    for line in markdown.splitlines():
        if line.startswith("|"):
            if not re.fullmatch(r"\|(:?-+:?\|)+", line.strip()):
                table.append(line)
            continue
        flush()
        text = _visible(line.lstrip("#").strip())
        if line.startswith("# "):
            height += 36 * max(1, -(-len(text) // int(per_line * 0.55)))
        elif line.startswith("## "):
            height += 30 * max(1, -(-len(text) // int(per_line * 0.7)))
        elif line.startswith("### "):
            height += 26
        elif not text:
            height += 6
        else:
            height += 19 * max(1, -(-len(text) // int(per_line))) + 6
    flush()
    return height


def layout(sections):
    """(section, column, row, columnSpan, rowSpan) for each section: bands stacked top to bottom, each band as tall
    as its tallest section needs (whole grid rows), so content is neither clipped nor followed by empty space."""
    out, row = [], 1
    for band in BANDS:
        spans = {name: -(-(estimate_height(sections[name], cols) + GAP_PX) // (CELL_PX + GAP_PX)) for name, cols in band}
        rows = max(1, min(max(spans.values()), 12))
        column = 1
        for name, cols in band:
            out.append((name, column, row, cols, rows))
            column += cols
        row += rows
    return out


def plan_widgets(existing, sections):
    """The dashboard's new widget list: one Markdown widget per section, updated in place by name."""
    by_name = {w.get("name"): w for w in existing}
    widgets = []
    for name, column, row, columns, rows in layout(sections):
        old = by_name.get(PREFIX + name, {})
        widget = {"name": PREFIX + name, "contributionId": MARKDOWN, "settings": sections[name],
                  "settingsVersion": {"major": 1, "minor": 0, "patch": 0},
                  "position": {"column": column, "row": row}, "size": {"columnSpan": columns, "rowSpan": rows}}
        if old.get("id"):
            widget.update(id=old["id"], eTag=old.get("eTag"))
        widgets.append(widget)
    return widgets


def publish(http, project_url, dashboard_id, sections, team=""):
    """Replace the dashboard's widgets and title (eTag-checked). `http` is a clients._Http with Azure DevOps auth.
    `team` (id or name) addresses a team dashboard, which lists under the team instead of a person."""
    scope = f"{project_url.rstrip('/')}/{quote(team)}" if team else project_url.rstrip("/")
    url = f"{scope}/_apis/dashboard/dashboards/{dashboard_id}?api-version=7.1-preview.3"
    dashboard = http.request("GET", url)
    body = {k: v for k, v in dashboard.items() if k not in ("_links", "url", "widgets")}
    body["name"] = DASHBOARD_NAME
    body["description"] = f"{TITLE}: live status, calls to action, planned runs, PRs, runs and recovery"
    body["widgets"] = plan_widgets(dashboard.get("widgets", []), sections)
    return http.request("PUT", url, body)
