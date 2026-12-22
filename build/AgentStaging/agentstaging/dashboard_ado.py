"""Azure DevOps "Agentic Staging" dashboard (WI-55): renders the live snapshot from `dashboard_live` into Markdown
widgets and lays them out next to the native build-history widgets.

`render_sections` is pure and unit tested. `publish` replaces the dashboard's widget list in one call (guarded by the
dashboard eTag): managed Markdown widgets are matched by name and updated in place, build-history widgets are kept and
repositioned, other widgets are dropped. Run it with `python -m agentstaging dashboard-publish` (the
WinUI-Staging-Dashboard pipeline does this on a schedule).
"""

from datetime import datetime, timedelta, timezone

from . import STAGING_BRANCH

IST = timezone(timedelta(hours=5, minutes=30))
MARKDOWN = "ms.vss-dashboards-web.Microsoft.VisualStudioOnline.Dashboards.MarkdownWidget"
BUILD_CHART = "ms.vss-dashboards-web.Microsoft.VisualStudioOnline.Dashboards.BuildChartWidget"
PREFIX = "agentstaging:"
ICON = {"pass": "🟢", "fail": "🔴", "running": "🔵", "cancelled": "⚪", "skipped": "⚫", "pending": "⚪", "warn": "🟡",
        "ok": "🟢", "bad": "🔴", "run": "🔵", "idle": "⚪", "-": "▫️", "info": "🔵", "test": "🔴", "build": "🟤",
        "infra": "🟣", "plan": "🟣"}
# (section, column, row, columnSpan, rowSpan); build-history widgets are placed by pipeline name.
LAYOUT = [
    ("status", 1, 1, 6, 2), ("pipeline", 1, 3, 10, 2), ("prs", 1, 5, 10, 3), ("runs", 1, 8, 6, 3),
    ("trend", 7, 8, 4, 3), ("promotion", 1, 11, 5, 3), ("incidents", 6, 11, 5, 3), ("notifications", 1, 14, 5, 3),
    ("overrides", 6, 14, 5, 3), ("pools", 1, 17, 4, 2),
]
CHARTS = [
    ("WinUI-Staging-Validation", 7, 1), ("WinUI-Staging-Promotion", 9, 1), ("WinUI-Staging-Culprit", 7, 2),
    ("WinUI-Staging-Probe", 9, 2), ("WinUI-Staging-Revert", 5, 17), ("WinUI-Staging-SyncMain", 7, 17),
    ("WinUI-Staging-PromotionMonitor", 9, 17), ("WinUI-Staging-HealthCheck", 5, 18),
    ("WinUI-Staging-ShadowBvt", 7, 18), ("WinUI-Staging-AgentReview", 9, 18),
]
COLUMNS = [("waiting-on-review", "Waiting on review"), ("waiting-on-author", "Waiting on author"),
           ("merged-in-staging", "Merged in staging"), ("in-lkg", "Part of LKG"), ("promoted", "Promoted to main")]


def _dt(text):
    try:
        return datetime.fromisoformat(str(text).replace("Z", "+00:00")) if text else None
    except ValueError:
        return None


def _when(text):
    value = _dt(text)
    return value.astimezone(IST).strftime("%d %b %H:%M") if value else "-"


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


def _status_tone(status):
    return {"healthy": "ok", "running": "run", "failing": "warn", "frozen": "warn", "stalled": "bad"}.get(status, "idle")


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
            items.append((r["finishedAt"], "infra" if kind == "infra" else "fail",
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


def render_sections(snapshot, links):
    """Markdown for each managed widget. `links`: validationRuns, pipelines, trackingIssue, docs, prs (URLs)."""
    now = _dt(snapshot["generatedAt"]) or datetime.now(timezone.utc)
    runs, lkg = snapshot["runs"], snapshot["lkg"]
    latest = lkg.get("latest")
    board = snapshot.get("prBoard", {})
    validated = [r for r in runs if r["outcome"] in ("pass", "fail")]
    last = validated[0] if validated else None
    promotions = snapshot.get("promotions", [])
    open_promo = next((p for p in promotions if p["state"] == "OPEN"), None)
    merged = sorted((p for p in promotions if p["state"] == "MERGED"), key=lambda p: p.get("mergedAt") or "")
    incs = incidents(snapshot)
    open_incs = [i for i in incs if i["state"] == "open"]
    reverts = snapshot.get("reverts", [])
    open_reverts = [p for p in reverts if p["state"] == "OPEN"]
    pools = snapshot.get("pools", [])
    status = snapshot["status"]
    frozen = snapshot.get("frozen")  # None: the frozen flag could not be read (shown as unknown, never as open)
    intake = {True: ("warn", "fix/revert only"), False: ("ok", "open")}.get(frozen, ("warn", "state unknown"))
    intake_text = {True: "intake frozen (fix/revert only)", False: "intake open"}.get(
        frozen, "⚠️ intake state unknown (frozen flag unreadable)")
    sections = {}

    lkg_age = (now - _dt(latest["createdAt"])).total_seconds() / 86400 if latest else 99
    kpis = [
        (f"{ICON[_status_tone(status)]} **{status}**",
         intake_text + (f" · last run {last['outcome']} {_ago(last['finishedAt'], now)}" if last else "")),
        (f"{ICON['ok' if lkg_age <= 2 else 'warn']} **{_short(latest['sha'])}**" if latest else "⚪ **none**",
         f"{latest['tag'].replace('staging-lkg/', '')} · {_ago(latest['createdAt'], now)} · "
         f"{latest.get('commitsSince', 0)} commits since" if latest else "no LKG yet"),
        (f"🔵 **#{open_promo['number']} open**" if open_promo else
         f"🟢 **merged {_ago(merged[-1]['mergedAt'], now)}**" if merged else "🟡 **never promoted**",
         "weekdays 08:00 IST, only from a new LKG"),
        (f"{ICON['bad' if open_incs else 'ok']} **{len(open_incs)} open**",
         ", ".join(i["id"] for i in open_incs) or f"{len(incs)} in 30 days"),
        (f"{ICON['warn' if open_reverts else 'ok']} **{len(open_reverts)} open**",
         ", ".join(_link(f"#{p['number']}", p["url"]) for p in open_reverts) or f"{len(reverts)} in 30 days"),
        (f"🟢 **{sum(p['online'] for p in pools)} online**" if pools else "⚪ **-**",
         f"{len(pools)} pools · {sum(p['stagingJobs']['waiting'] for p in pools)} staging jobs waiting"),
    ]
    sections["status"] = "\n".join([
        f"## WinUI agentic staging · `{STAGING_BRANCH}` @ `{_short(lkg.get('head'))}`",
        _table(["Staging", "Last known good", "Promotion to main", "Incidents", "Reverts", "Machine pools"],
               [[k[0] for k in kpis], [k[1] for k in kpis]]),
        "",
        f"Updated {_when(snapshot['generatedAt'])} IST (every 30 min) · plan: {_md(snapshot.get('plan', {}).get('reason'))}"
        + "".join(f" · {_link(name, url)}" for name, url in (("Pipelines", links.get("pipelines")),
                                                              ("Open staging PRs", links.get("prs")),
                                                              ("Tracking issue", links.get("trackingIssue")),
                                                              ("Docs", links.get("docs"))) if url),
    ] + ([f"\n⚠️ Data sources with errors: {_md('; '.join(snapshot['errors']), 300)}"] if snapshot.get("errors") else []))

    stages = (last or {}).get("stages", {})
    tone = {"pass": "ok", "fail": "bad", "running": "run", "cancelled": "warn"}
    recent = {k: next((r for r in snapshot.get("recovery", []) if r["pipeline"] == k), None)
              for k in ("sync", "culprit", "probe", "revert")}

    def rec(r):
        if not r:
            return "idle", "-"
        state = "run" if r["status"] != "completed" else "ok" if r["result"] == "succeeded" else "bad"
        return state, f"{r['result'] or r['status']} {_ago(r['queuedAt'], now)}"

    waiting = len(board.get("waiting-on-review", [])) + len(board.get("waiting-on-author", []))
    lane1 = [
        ("Agent PRs", "run" if waiting else "idle", f"{waiting} open"),
        ("Review + sign-off", "warn" if board.get("waiting-on-author") else "ok",
         f"{len(board.get('waiting-on-review', []))} review · {len(board.get('waiting-on-author', []))} author"),
        ("Merge queue", *intake),
        ("Staging branch", _status_tone(status), f"{latest.get('commitsSince', 0) if latest else '?'} since LKG"),
        ("Plan (every 6 h)", "bad" if status == "stalled" else "ok", "stalled" if status == "stalled" else "scheduled"),
        ("Build x64+arm64", tone.get(stages.get("build"), "idle"), stages.get("build", "-")),
        ("BVT", tone.get(stages.get("bvt"), "idle"), stages.get("bvt", "-")),
        ("Change tests", tone.get(stages.get("changeTests"), "idle"), stages.get("changeTests", "-")),
        ("Finish", tone.get((last or {}).get("outcome"), "idle"),
         f"fail ({last['failureType'] or 'test'})" if last and last["outcome"] == "fail" else (last or {}).get("outcome", "-")),
    ]
    last_cut = next((c for c in snapshot.get("promotionCuts", []) if c.get("status") == "completed"), None)
    lane2 = [
        ("Finish (pass)", "ok" if last and last["outcome"] == "pass" else "idle", "green run"),
        ("LKG tag", "ok" if lkg_age <= 2 else "warn", _ago(latest["createdAt"], now) if latest else "none"),
        ("Promotion PR", "run" if open_promo else "bad" if last_cut and last_cut.get("result") == "failed" else "idle",
         f"#{open_promo['number']} open" if open_promo else (last_cut or {}).get("reason", "-")),
        ("main (true merge)", "ok" if merged else "idle", "promoted" if merged else "not yet"),
        ("Sync main 03:00", *rec(recent["sync"])),
        ("Staging branch", _status_tone(status), "merged into staging"),
    ]
    lane3 = [
        ("Finish (fail)", "bad" if last and last["outcome"] == "fail" else "idle", "test or build failure"),
        ("Freeze + notify", "bad" if frozen else "warn" if frozen is None else "idle",
         "frozen" if frozen else "unknown" if frozen is None else "-"),
        ("Culprit search", *rec(recent["culprit"])),
        ("Probes", *rec(recent["probe"])),
        ("Revert PR", "warn" if open_reverts else "idle", "open" if open_reverts else "-"),
        ("Merge queue", intake[0], "revert lands"),
    ]

    def lane(steps):
        header = " | ➜ | ".join(f"{ICON[t]} **{_md(n)}**" for n, t, _ in steps)
        cells = " | | ".join(_md(d, 28) for _, _, d in steps)
        return f"| {header} |\n|" + "---|" * (2 * len(steps) - 1) + f"\n| {cells} |"

    sections["pipeline"] = "\n".join([
        "### Staging pipeline", "**Intake and validation** (stages show the latest validated run)", lane(lane1),
        "", "**LKG and promotion**", lane(lane2), "", "**Failure recovery**", lane(lane3),
        "", "🟢 pass/ok · 🔴 failed · 🟡 attention · 🔵 running · ⚪ idle"])

    rows, depth = [], 8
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
    sections["prs"] = "### Pull requests into staging (last 30 days)\n" + _table(
        [f"{label} ({len(board.get(key, []))})" for key, label in COLUMNS], rows or [["none"] + [""] * 4])

    def pill(value):
        return f"{ICON.get(value, '▫️')} {value}"

    run_rows = [[_link(r["id"], r["url"]), _when(r["queuedAt"]), f"`{_short(r['sha'])}`", pill(r["stages"].get("build", "-")),
                 pill(r["stages"].get("bvt", "-")), pill(r["stages"].get("changeTests", "-")), pill(r["infra"]),
                 f"{ICON[r['failureType'] or 'test']} fail ({r['failureType'] or 'test'})" if r["outcome"] == "fail"
                 else pill(r["outcome"]), f"{r['minutes'] // 60}h {r['minutes'] % 60:02d}m", _md(r["incident"]) or "-"]
                for r in runs[:12]]
    sections["runs"] = "\n".join([
        "### Recent validation runs",
        _table(["Run", "Queued (IST)", "Commit", "Build", "BVT", "Change tests", "Infra", "Result", "Time", "Incident"],
               run_rows or [["none"] + [""] * 9]),
        "", f"{snapshot.get('skippedRuns', 0)} scheduled runs in 30 days skipped without building (head already "
            f"validated, lock held or stalled). Retry failed jobs from the run page."])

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
               [[_md(t["tag"]), f"`{_short(t['sha'])}`", _when(t["createdAt"])] for t in lkg.get("history", [])[:5]]
               or [["none", "", ""]])])

    cut_rows = []
    for c in snapshot.get("promotionCuts", [])[:6]:
        outcome = "🔵 running" if c.get("status") != "completed" else "🟢 PR cut" if c.get("cut") and \
            c.get("result") == "succeeded" else "🔴 cut failed" if c.get("cut") else "⚪ skipped"
        cut_rows.append([_link(c["id"], c.get("url")), _when(c["queuedAt"]), outcome, _md(c.get("reason") or c.get("result"), 60)])
    sections["promotion"] = "\n".join([
        "### Promotion to main",
        _table(["PR", "Title", "State", "Opened (IST)", "Merged (IST)"],
               [[_link("#" + str(p["number"]), p["url"]), _md(p["title"], 40), p["state"].lower(), _when(p["createdAt"]),
                 _when(p.get("mergedAt"))] for p in promotions[:5]] or [["none", "", "", "", ""]]),
        "", "**Daily cuts**", _table(["Run", "When (IST)", "Outcome", "Reason"], cut_rows or [["none", "", "", ""]])])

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
                 _md(r.get("incident")) or "-", f"`{_short(r.get('sha'))}`" if r.get("sha") else "-"]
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
    sections["overrides"] = "\n".join([
        "### Overrides",
        f"Slash commands: {where}; the Promotion Monitor applies them within about 10 minutes after checking your "
        "role. Every command needs a reason and is audited.",
        _table(["Situation", "Action"], [
            ["Pipeline stalled", "`/staging resume <reason>`"],
            ["Run validation now", f"`/staging run-now <reason>` or {_link('run the Validation pipeline', links.get('validationRuns'))}"],
            ["Retry a failed stage", _link(f"open run {failed['id']} ▸ Rerun failed jobs", failed["url"]) if failed
             else "open the failed run ▸ Rerun failed jobs"],
            ["Revert a confirmed culprit", f"`/approve-revert {open_incs[0]['id'] if open_incs else '<incident>'} <reason>`"],
            ["Roll back to the LKG", "`/staging rollback <reason>`"],
            ["Freeze / unfreeze intake", "`/staging freeze <reason>` · `/staging unfreeze <reason>`"],
            ["Promote now / resume promotion", "`/promotion promote <reason>` · `/promotion resume <reason>`"],
            ["Emergency stop", "`/staging kill-switch on <reason>` (off to release)"],
        ]),
        "", "**Recent overrides**",
        _table(["When (IST)", "Who", "Command"],
               [[_when(o["at"]), _md(o["actor"]), _link(o["command"], o["url"])] for o in snapshot.get("overrides", [])[:6]]
               or [["none", "", ""]])])

    sections["pools"] = "### Machine pools\n" + _table(
        ["Pool", "Online", "Busy", "Idle", "Offline", "Busy %", "Staging jobs"],
        [[_md(p["name"]) + (" (hosted)" if p.get("hosted") else ""), p["online"], p["busy"], p["idle"], p["offline"],
          f"{p['utilization']}%", f"{p['stagingJobs']['running']} running, {p['stagingJobs']['waiting']} waiting"]
         for p in pools] or [["no data", "", "", "", "", "", ""]]) + \
        "\n\nPools used by the latest validation run. Elastic pools keep deprovisioned machines as offline."
    return sections


def plan_widgets(existing, sections):
    """The dashboard's new widget list: managed Markdown widgets (updated by name), build charts repositioned."""
    by_name = {w.get("name"): w for w in existing}
    widgets = []
    for name, column, row, columns, rows in LAYOUT:
        old = by_name.get(PREFIX + name, {})
        widget = {"name": PREFIX + name, "contributionId": MARKDOWN, "settings": sections[name],
                  "settingsVersion": {"major": 1, "minor": 0, "patch": 0},
                  "position": {"column": column, "row": row}, "size": {"columnSpan": columns, "rowSpan": rows}}
        if old.get("id"):
            widget.update(id=old["id"], eTag=old.get("eTag"))
        widgets.append(widget)
    placed = {name: (column, row) for name, column, row in CHARTS}
    for w in existing:
        if w.get("contributionId") == BUILD_CHART and w.get("name") in placed:
            column, row = placed[w["name"]]
            widgets.append({k: w[k] for k in ("id", "eTag", "name", "contributionId", "settings", "settingsVersion", "size")
                            if k in w} | {"position": {"column": column, "row": row}})
    return widgets


def publish(http, project_url, dashboard_id, sections):
    """Replace the dashboard's widgets (eTag-checked). `http` is a clients._Http with Azure DevOps auth."""
    url = f"{project_url.rstrip('/')}/_apis/dashboard/dashboards/{dashboard_id}?api-version=7.1-preview.3"
    dashboard = http.request("GET", url)
    body = {k: v for k, v in dashboard.items() if k not in ("_links", "url", "widgets")}
    body["widgets"] = plan_widgets(dashboard.get("widgets", []), sections)
    return http.request("PUT", url, body)
