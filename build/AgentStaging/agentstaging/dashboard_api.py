"""Read models and control endpoint logic for the Staging Control Center (WI-55).

Pure functions over the Store so they can be unit-tested and hosted by any web runtime. The Azure
Functions host in build/AgentStaging/dashboard/api/function_app.py is a thin shim around them.
Authentication: Azure Static Web Apps with the GitHub identity provider. The client principal's
`userDetails` is the GitHub login; roles are resolved from team membership, never from the client.
"""

import base64
import json

from .models import PipelineState, utc_iso

RECENT_LIMIT = 20


def _values(store, table, limit=None, newest_first=True):
    rows = [stored.value for _, stored in store.list(table)]
    if newest_first:
        rows.reverse()
    return rows[:limit] if limit else rows


def build_status(store, now) -> dict:
    stored = store.get("state", "pipeline")
    state = PipelineState.from_dict(stored.value) if stored else PipelineState()
    incidents = _values(store, "incidents")
    open_incidents = [i for i in incidents if i.get("state") not in ("resolved", "superseded")]
    lkgs = _values(store, "lkg", RECENT_LIMIT)
    runs = _values(store, "runs", RECENT_LIMIT)
    promotions = _values(store, "promotions", RECENT_LIMIT)
    if state.killSwitch:
        health = "kill-switch"
    elif state.stalled:
        health = "stalled"
    elif state.consecutiveFailures:
        health = "failing"
    else:
        health = "healthy"
    return {
        "generatedAt": utc_iso(now),
        "health": health,
        "pipeline": state.to_dict(),
        "lkg": lkgs[0] if lkgs else None,
        "lkgHistory": lkgs,
        "runs": runs,
        "openIncidents": open_incidents,
        "culpritPrs": sorted({pr for i in open_incidents for pr in i.get("culprits", [])}),
        "suspectPrs": sorted({pr for i in open_incidents for pr in i.get("suspects", [])}),
        "promotions": promotions,
        "openPromotion": next((p for p in promotions if p.get("state") == "open"), None),
        "requests": _values(store, "requests", RECENT_LIMIT),
        "audit": _values(store, "audit", RECENT_LIMIT),
    }


def parse_principal(header_value: str):
    """Decode the x-ms-client-principal header set by Static Web Apps. Returns the GitHub login or None."""
    if not header_value:
        return None
    try:
        principal = json.loads(base64.b64decode(header_value))
    except (ValueError, json.JSONDecodeError):
        return None
    if principal.get("identityProvider") != "github":
        return None
    return principal.get("userDetails") or None


# Dashboard control -> slash command text (the same command handler as GitHub comments).
CONTROLS = {
    "resume": "/staging resume",
    "pause": "/staging pause",
    "run-now": "/staging run-now",
    "freeze": "/staging freeze",
    "unfreeze": "/staging unfreeze",
    "sync-now": "/staging sync",
    "rollback": "/staging rollback",
    "kill-switch-on": "/staging kill-switch on",
    "kill-switch-off": "/staging kill-switch off",
    "promotion-resume": "/promotion resume",
    "promote": "/promotion promote",
}


def control_to_command(body: dict) -> str:
    """Translate a dashboard request body into slash-command text. Raises ValueError when invalid."""
    control = body.get("control", "")
    reason = (body.get("reason") or "").strip()
    if not reason:
        raise ValueError("a reason is required for every control")
    if body.get("confirm") is not True:
        raise ValueError("confirmation is required")
    if control == "interval":
        hours = int(body.get("hours", 0))
        return f"/staging interval {hours} {reason}"
    if control == "approve-revert":
        return f"/approve-revert {body['incident']} {reason}"
    if control == "invalidate-lkg":
        return f"/lkg invalidate {body['tag']} {reason}"
    if control == "eject":
        return f"/eject {int(body['pr'])} {reason}"
    if control == "reject":
        return f"/reject {reason}"
    if control == "override":
        return f"/agent-review override {reason}"
    if control not in CONTROLS:
        raise ValueError(f"unknown control {control!r}")
    return f"{CONTROLS[control]} {reason}"


def handle_command(store, actor, body, teams, owners, now):
    """Authorize and apply one dashboard control. Returns (http_status, response_dict)."""
    from . import audit, commands
    from .models import AuditEntry

    if not actor:
        return 401, {"error": "sign in with GitHub"}
    try:
        text = control_to_command(body)
    except (ValueError, KeyError) as error:
        return 400, {"error": str(error)}
    cmd = commands.parse_command(text)
    if cmd is None:
        return 400, {"error": "unrecognized control"}
    allowed, reason = commands.authorize(cmd, actor, teams, owners)
    if not allowed:
        audit.record(store, AuditEntry(at=utc_iso(now), actor=actor, action=cmd.name, reason=reason,
                                       source="dashboard", result="denied"))
        return 403, {"error": reason}
    entry = commands.apply_command(cmd, actor, store, now)
    entry_dict = entry.to_dict()
    entry_dict["source"] = "dashboard"
    return 200, {"ok": True, "audit": entry_dict}


def verify_webhook_signature(secret: str, body: bytes, signature_header: str) -> bool:
    """GitHub `X-Hub-Signature-256` check (HMAC-SHA256 of the raw body)."""
    import hashlib
    import hmac

    if not secret or not signature_header or not signature_header.startswith("sha256="):
        return False
    expected = "sha256=" + hmac.new(secret.encode(), body, hashlib.sha256).hexdigest()
    return hmac.compare_digest(expected, signature_header)


COMMAND_PREFIXES = ("/staging", "/promotion", "/lkg", "/approve-revert", "/agent-review", "/eject", "/reject")


def handle_webhook(store, event: str, payload: dict, teams, owners, now, repo="microsoft/microsoft-ui-xaml"):
    """Slash commands from issue/PR comments delivered by the Gatekeeper App webhook (WI-25).

    Returns (http_status, response_dict). Comments without a command are acknowledged and ignored.
    """
    from . import audit, commands
    from .models import AuditEntry

    if event != "issue_comment" or payload.get("action") != "created":
        return 202, {"ignored": "event"}
    if (payload.get("repository") or {}).get("full_name") != repo:
        return 202, {"ignored": "repository"}
    comment = payload.get("comment") or {}
    body = comment.get("body") or ""
    if not any(line.strip().startswith(COMMAND_PREFIXES) for line in body.splitlines()):
        return 202, {"ignored": "no command"}
    actor = (comment.get("user") or {}).get("login", "")
    if (comment.get("user") or {}).get("type") == "Bot":
        return 202, {"ignored": "bot"}
    cmd = commands.parse_command(body)
    if cmd is None:
        return 202, {"ignored": "unparsed"}
    # Claim the comment before acting so webhook delivery, its retries and comment polling run a command once.
    claimed = comment.get("id") is not None
    if claimed:
        from .store import ConflictError

        try:
            store.create("comments", str(comment["id"]), {"at": utc_iso(now), "actor": actor})
        except ConflictError:
            return 202, {"ignored": "already handled"}

    def outcome(result, **extra):
        # The claim carries the outcome so the dashboard can show exactly what happened to this comment. Reporting
        # only: a failed write leaves the row unconfirmed and must not stop the poll before queued requests drain.
        if not claimed:
            return
        try:
            store.update("comments", str(comment["id"]), lambda v: dict(v, action=cmd.name, result=result, **extra))
        except Exception as error:
            print(f"##vso[task.logissue type=warning]comment {comment['id']}: could not record outcome "
                  f"{result}: {str(error)[:200]}")

    allowed, reason = commands.authorize(cmd, actor, teams, owners)
    if not allowed:
        audit.record(store, AuditEntry(at=utc_iso(now), actor=actor, action=cmd.name, reason=reason,
                                       source="github-comment", result="denied",
                                       details={"commentId": comment.get("id")}))
        outcome("denied")
        return 200, {"denied": reason}
    try:
        entry = commands.apply_command(cmd, actor, store, now)
    except Exception:
        outcome("error")
        raise
    # Finish the request handoff before reporting: a retry skips this claimed comment, so a failed status write
    # must not leave a queued PR command without its PR.
    request_key = entry.details.get("requestKey")
    issue = payload.get("issue") or {}
    if issue.get("pull_request") and request_key:
        store.update("requests", request_key, lambda v: dict(v, pr=issue.get("number")))
    # A queued command is only requested here; the Promotion Monitor runs it later and records the result on the
    # request, which the dashboard follows through `requestKey`.
    if request_key:
        outcome("queued", requestKey=request_key)
    else:
        outcome("ok")
    return 200, {"ok": True, "audit": entry.to_dict()}
