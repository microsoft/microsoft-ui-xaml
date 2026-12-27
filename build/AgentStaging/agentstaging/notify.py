"""Builds staging-break, infra, stall and promotion-break notifications (WI-45, spec §6, §21, §22, §25, §29).

Pure policy: returns `Notification` records and ADO/Teams payloads. `cli.py` sends them through
`clients.py` and appends each sent `dedupeKey` to `incident.notifications`.
"""

from dataclasses import dataclass, field
from datetime import datetime, timedelta, timezone
import html
from typing import Optional

from .area_tests import ado_area_path, areas_for_files
from .models import FAILURE_INFRA, Incident, Record, StagingCommit, ValidationRun

CHANNELS = ("teams", "pr-comment", "ado-task", "issue")
IST = timezone(timedelta(hours=5, minutes=30))
IST_WORK_START_HOUR = 9
IST_WORK_END_HOUR = 18
MANUAL_ACTIONS_NOTE = ("Outside IST working hours: automatic actions continue, but manual actions "
                       "(resume, rollback, revert approval) wait for the next IST working day.")


@dataclass
class Notification(Record):
    channel: str                # teams | pr-comment | ado-task | issue
    audience: list              # GitHub logins or teams
    title: str
    body: str
    severity: str = "warning"   # info | warning | high
    dedupeKey: str = ""
    incidentId: str = ""
    target: Optional[int] = None    # PR number for pr-comment
    links: list = field(default_factory=list)   # {"title","url"}
    tags: list = field(default_factory=list)
    areaPath: str = ""


def is_ist_working_hours(now: datetime) -> bool:
    local = now.astimezone(IST)
    return local.weekday() < 5 and IST_WORK_START_HOUR <= local.hour < IST_WORK_END_HOUR


def _as(cls, value):
    if value is None or isinstance(value, cls):
        return value
    return cls.from_dict(value)


def _is_team(login: str) -> bool:
    return not login or login.startswith("@") or "/" in login


def pipeline_owner(owners: dict) -> str:
    return (owners.get("currentPipelineOwner") or (owners.get("roles") or {}).get("pipelineOwner")
            or owners.get("namedContact", ""))


def _person(login: str, owners: dict) -> str:
    """An ADO task needs a person; fall back to the named contact for teams or blanks."""
    return owners.get("namedContact", "") if _is_team(login) else login


def _unique(items) -> list:
    out = []
    for item in items:
        if item and item not in out:
            out.append(item)
    return out


def dedupe_key(incident, channel: str, stage: str) -> str:
    incident_id = incident if isinstance(incident, str) else _as(Incident, incident).id
    return f"{incident_id}|{channel}|{stage}"


def _commits(run) -> dict:
    return {c.pr: c for c in (StagingCommit.from_dict(x) if isinstance(x, dict) else x for x in run.window)}


def _pr_owner(pr: int, commits: dict, owners: dict) -> str:
    c = commits.get(pr)
    return (c.owner or c.author) if c and (c.owner or c.author) else owners.get("namedContact", "")


def _links(run) -> list:
    links = []
    if run is not None and run.url:
        links.append({"title": f"Validation run {run.runId}", "url": run.url})
    return links


def _summary(incident, run) -> str:
    lines = [f"Incident {incident.id} ({incident.kind}, {incident.state})."]
    if run is not None:
        lines.append(f"Run {run.runId} on {run.sha[:10]} failed ({run.failureType or 'unknown'}); "
                     f"baseline LKG {run.lkgSha[:10]}.")
        for f in run.failures[:5]:
            lines.append(f"- {f.get('test')} [{f.get('arch')}]: {f.get('signature') or f.get('message', '')}")
        for e in run.buildErrors[:5]:
            lines.append(f"- {e.get('arch')} {e.get('file')}:{e.get('line')}: {e.get('message')}")
        if run.infraReason:
            lines.append(f"Infra reason: {run.infraReason}")
    return "\n".join(lines)


def _area_path(prs, commits, area_tests, area_owners) -> str:
    files = [f for pr in prs if pr in commits for f in commits[pr].files]
    areas = areas_for_files(files, area_owners) if area_owners else []
    return ado_area_path(areas, area_tests)


def _working_hours_note(body: str, now) -> str:
    if now is not None and not is_ist_working_hours(now):
        return body + "\n\n" + MANUAL_ACTIONS_NOTE
    return body


def incident_notifications(incident, run, owners, area_tests, area_owners=None, stalled=False,
                           now=None) -> list:
    """Notifications for one incident stage; ones already in `incident.notifications` are skipped."""
    incident = _as(Incident, incident)
    run = _as(ValidationRun, run)
    owners = owners or {}
    commits = _commits(run) if run is not None else {}
    po = pipeline_owner(owners)
    stage = incident.state
    links = _links(run)
    summary = _summary(incident, run)
    out = []

    def add(channel, audience, title, body, severity, key_stage, **extra):
        out.append(Notification(channel=channel, audience=_unique(audience), title=title,
                                body=_working_hours_note(body, now), severity=severity,
                                dedupeKey=dedupe_key(incident, channel, key_stage),
                                incidentId=incident.id, links=links, **extra))

    infra = incident.kind == "infra" or incident.failureType == FAILURE_INFRA
    if infra:
        contacts = list(owners.get("infraContacts") or [])
        tags = ["staging-break", "infra"]
        add("teams", [po] + contacts, f"Staging validation infra failure ({incident.id})",
            summary + "\nNo culprit search or revert; the next scheduled run is the retry.", "warning", stage)
        add("ado-task", [_person(po, owners)], f"[staging-break][infra] {incident.id}", summary, "warning",
            stage, tags=tags, areaPath=ado_area_path([], area_tests))
    elif incident.culprits:
        culprit_owners = _unique(_pr_owner(pr, commits, owners) for pr in incident.culprits)
        prs = ", ".join(f"#{pr}" for pr in incident.culprits)
        for pr in incident.culprits:
            add("pr-comment", [_pr_owner(pr, commits, owners)], f"Staging break caused by #{pr}",
                summary + f"\nThis PR is a confirmed culprit. Fix it with a PR that references "
                          f"`Fixes-staging-break: {incident.id}` before the next run, or it will be reverted.",
                "warning", f"{stage}#pr{pr}", target=pr)
        add("teams", culprit_owners + [po], f"Staging break: culprit {prs} ({incident.id})", summary,
            "warning", stage)
        add("ado-task", [_person(culprit_owners[0], owners)], f"[staging-break] {incident.id}: {prs}",
            summary, "warning", stage, tags=["staging-break", "product"],
            areaPath=_area_path(incident.culprits, commits, area_tests, area_owners))
    else:
        suspects = list(incident.suspects)
        suspect_owners = _unique(_pr_owner(pr, commits, owners) for pr in suspects)
        ranked = ", ".join(f"#{pr}" for pr in suspects) or "none"
        add("teams", suspect_owners + [po], f"Staging break: culprit not confirmed ({incident.id})",
            summary + f"\nRanked suspects: {ranked}.", "warning", stage)
        add("ado-task", [_person(po, owners)], f"[staging-break] {incident.id}: culprit not confirmed",
            summary + f"\nRanked suspects: {ranked}.", "warning", stage, tags=["staging-break", "product"],
            areaPath=_area_path(suspects, commits, area_tests, area_owners))

    if stalled:
        add("teams", [po], f"Staging pipeline stalled ({incident.id})",
            summary + "\nThe schedule is disabled. Fix, revert or roll back, then run `/staging resume`.",
            "high", "stalled")

    sent = set(incident.notifications)
    return [n for n in out if n.dedupeKey not in sent]


PROMOTION_KINDS = {
    "infra": "infra failure",
    "pre-existing-main": "failure pre-existing on main",
    "batch-caused": "failure caused by the batch",
    "flaky": "flaky beyond the pipeline rule",
    "recut-failed": "re-cut failed",
    "paused": "promotion paused",
}


def promotion_notifications(record: dict, kind: str, owners: dict, now=None) -> list:
    """Teams + PR status comment + one ADO task per promotion PR (spec §25)."""
    owners = owners or {}
    pr = record.get("pr")
    po = pipeline_owner(owners)
    culprit_owners = _unique(c.get("owner") if isinstance(c, dict) else None
                             for c in record.get("culprits") or [])
    assignee = _person(culprit_owners[0], owners) if culprit_owners else _person(po, owners)
    attempt = record.get("attempts", 0)
    incident_id = record.get("incidentId") or f"promotion-{pr}"
    stage = f"{kind}:{attempt}"
    what = PROMOTION_KINDS.get(kind, kind)
    body = f"Promotion PR #{pr} ({record.get('branch', '')}, LKG {record.get('lkgTag', '')}): {what}."
    if record.get("url"):
        links = [{"title": f"Promotion PR #{pr}", "url": record["url"]}]
    else:
        links = []
    severity = "high" if kind in ("paused", "recut-failed") else "warning"
    body = _working_hours_note(body, now)
    out = [
        Notification("teams", _unique(culprit_owners + [po]), f"Promotion break: {what} (#{pr})", body,
                     severity, f"{incident_id}|teams|{stage}", incident_id, links=links),
        Notification("pr-comment", _unique([po]), f"Promotion status: {what}", body, severity,
                     f"{incident_id}|pr-comment|{stage}", incident_id, target=pr, links=links),
        Notification("ado-task", [assignee], f"[promotion-break][{kind}] Promotion PR #{pr}", body, severity,
                     f"{incident_id}|ado-task|{stage}", incident_id, links=links,
                     tags=["promotion-break", kind]),
    ]
    sent = set(record.get("notifications") or [])
    return [n for n in out if n.dedupeKey not in sent]


def ado_task_payload(incident, assignee, area_path, tags) -> list:
    """JSON-patch document for creating or updating the incident's ADO Task."""
    incident = _as(Incident, incident)
    title = f"[{incident.kind}] {incident.id}"
    if incident.culprits:
        title += ": " + ", ".join(f"#{p}" for p in incident.culprits)
    rows = [("Incident", incident.id), ("Kind", incident.kind), ("State", incident.state),
            ("Failure type", incident.failureType), ("Run", incident.runId), ("Staging SHA", incident.sha),
            ("Suspects", ", ".join(f"#{p}" for p in incident.suspects)),
            ("Culprits", ", ".join(f"#{p}" for p in incident.culprits)),
            ("Opened", incident.openedAt)]
    description = "<table>" + "".join(
        f"<tr><td><b>{html.escape(k)}</b></td><td>{html.escape(str(v or ''))}</td></tr>" for k, v in rows
    ) + "</table>"
    patch = [
        {"op": "add", "path": "/fields/System.Title", "value": title},
        {"op": "add", "path": "/fields/System.Description", "value": description},
        {"op": "add", "path": "/fields/System.Tags", "value": "; ".join(tags or [])},
    ]
    if assignee:
        patch.append({"op": "add", "path": "/fields/System.AssignedTo", "value": assignee})
    if area_path:
        patch.append({"op": "add", "path": "/fields/System.AreaPath", "value": area_path})
    return patch


def teams_card(notification) -> dict:
    n = _as(Notification, notification)
    color = {"high": "Attention", "warning": "Warning"}.get(n.severity, "Default")
    facts = [{"title": "Severity", "value": n.severity}]
    if n.incidentId:
        facts.append({"title": "Incident", "value": n.incidentId})
    if n.audience:
        facts.append({"title": "Owners", "value": ", ".join(n.audience)})
    if n.target:
        facts.append({"title": "PR", "value": f"#{n.target}"})
    return {
        "type": "AdaptiveCard",
        "$schema": "http://adaptivecards.io/schemas/adaptive-card.json",
        "version": "1.5",
        "body": [
            {"type": "TextBlock", "text": n.title, "weight": "Bolder", "size": "Medium", "color": color,
             "wrap": True},
            {"type": "TextBlock", "text": n.body, "wrap": True},
            {"type": "FactSet", "facts": facts},
        ],
        "actions": [{"type": "Action.OpenUrl", "title": l["title"], "url": l["url"]} for l in n.links],
    }
