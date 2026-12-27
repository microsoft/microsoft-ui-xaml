"""Slash commands from issue and PR comments (WI-25).

`process-requests` polls new comments and passes each one to `handle_webhook` as an `issue_comment` payload; the
command handler authorizes it from team membership and applies or queues it. The comment id is claimed first, so a
comment is handled once even when polling sees it again.
"""

from .models import utc_iso

COMMAND_PREFIXES = ("/staging", "/promotion", "/lkg", "/approve-revert", "/agent-review", "/eject", "/reject")


def handle_webhook(store, event: str, payload: dict, teams, owners, now, repo="microsoft/microsoft-ui-xaml"):
    """Handle one issue/PR comment in GitHub's `issue_comment` webhook payload shape (WI-25).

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
    # Claim the comment before acting so repeated polls (or a retried poll) run a command once.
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
