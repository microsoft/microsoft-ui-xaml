"""Operator slash commands from PR/issue comments (WI-25)."""

from dataclasses import dataclass, field
import re

from . import audit
from .models import AuditEntry, PipelineState, utc_iso

STATE_TABLE = "state"
STATE_KEY = "pipeline"
REQUESTS_TABLE = "requests"


@dataclass
class Command:
    name: str
    args: list = field(default_factory=list)
    reason: str = ""


STATE_COMMANDS = {
    "staging.resume", "staging.pause", "staging.freeze", "staging.unfreeze",
    "staging.interval", "staging.kill-switch", "promotion.resume",
}
OPERATOR_COMMANDS = {
    "agent-review.override", "agent-review.resolve", "approve-revert", "eject", "reject",
    "staging.resume", "staging.pause", "staging.freeze", "staging.unfreeze", "staging.sync",
    "staging.run-now", "staging.interval", "staging.rollback", "lkg.invalidate",
    "promotion.resume", "promotion.promote", "promotion.amend",
}


def _split(rest: str, count: int):
    """Split off `count` leading tokens; the remainder is the reason."""
    parts = rest.split(None, count)
    if len(parts) < count:
        return None, ""
    return parts[:count], (parts[count].strip() if len(parts) > count else "")


def _parse_line(line: str):
    match = re.match(r"^/([\w-]+)(?:\s+(.*))?$", line)
    if not match:
        return None
    verb, rest = match.group(1).lower(), (match.group(2) or "").strip()

    if verb == "agent-review":
        head, reason = _split(rest, 1)
        if not head:
            return None
        sub = head[0].lower()
        if sub == "override":
            args = []
            first = reason.split(None, 1)
            if first and first[0].lower() in ("primary", "verifier"):
                args = [first[0].lower()]
                reason = first[1].strip() if len(first) > 1 else ""
            return Command("agent-review.override", args, reason) if reason else None
        if sub == "resolve":
            pair, reason = _split(reason, 1)
            if pair and pair[0].lower() in ("confirm", "refute") and reason:
                return Command("agent-review.resolve", [pair[0].lower()], reason)
        return None
    if verb == "approve-revert":
        head, extra = _split(rest, 1)
        return Command("approve-revert", head, extra) if head else None
    if verb == "eject":
        head, reason = _split(rest, 1)
        if head and re.fullmatch(r"#?\d+", head[0]) and reason:
            return Command("eject", [head[0].lstrip("#")], reason)
        return None
    if verb == "reject":
        return Command("reject", [], rest) if rest else None
    if verb == "staging":
        head, reason = _split(rest, 1)
        if not head:
            return None
        sub = head[0].lower()
        if sub in ("resume", "pause", "freeze", "unfreeze", "sync", "run-now"):
            return Command(f"staging.{sub}", [], reason)
        if sub == "interval":
            value, reason = _split(reason, 1)
            if value and value[0] in ("1", "2", "3", "4", "6"):
                return Command("staging.interval", [value[0]], reason)
            return None
        if sub == "kill-switch":
            value, reason = _split(reason, 1)
            if value and value[0].lower() in ("on", "off") and reason:
                return Command("staging.kill-switch", [value[0].lower()], reason)
            return None
        if sub == "rollback":
            return Command("staging.rollback", [], reason) if reason else None
        return None
    if verb == "lkg":
        head, reason = _split(rest, 2)
        if head and head[0].lower() == "invalidate" and reason:
            return Command("lkg.invalidate", [head[1]], reason)
        return None
    if verb == "promotion":
        head, reason = _split(rest, 1)
        if head and head[0].lower() in ("resume", "promote"):
            return Command(f"promotion.{head[0].lower()}", [], reason)
        if head and head[0].lower() == "amend":
            return Command("promotion.amend", [], reason) if reason else None
        return None
    return None


def parse_command(text: str):
    """Return the first command found at the start of a line, ignoring fenced code and quotes."""
    in_fence = False
    for raw in (text or "").splitlines():
        line = raw.strip()
        if line.startswith("```") or line.startswith("~~~"):
            in_fence = not in_fence
            continue
        if in_fence or not line.startswith("/"):
            continue
        command = _parse_line(line)
        if command:
            return command
    return None


def _members(teams: dict, handle: str) -> set:
    if not handle:
        return set()
    bare = handle.lstrip("@")
    for key in (handle, bare, bare.split("/")[-1]):
        if key in teams:
            return {login.lower() for login in teams[key]}
    return set()


def authorize(cmd: Command, actor: str, teams: dict, owners: dict):
    login = (actor or "").lower()
    roles = owners.get("roles") or {}
    accountable = (owners.get("accountable") or "").lower()
    if cmd.name == "staging.kill-switch":
        if cmd.args == ["off"]:
            if login and login == accountable:
                return True, "accountable owner"
            return False, f"only the accountable owner ({owners.get('accountable')}) can turn the kill switch off"
        if login and (login == accountable or login in _members(teams, roles.get("killSwitchOwner"))):
            return True, "killSwitchOwner"
        return False, f"{actor} is not a kill-switch owner ({roles.get('killSwitchOwner')})"
    if cmd.name not in OPERATOR_COMMANDS:
        return False, f"unknown command {cmd.name}"
    for role in ("operator", "pipelineOwner"):
        if login and login in _members(teams, roles.get(role)):
            return True, role
    return False, f"{actor} is not an operator or pipeline owner ({roles.get('operator')})"


def _mutation(cmd: Command, now=None):
    def mutate(state: dict) -> dict:
        if cmd.name == "staging.resume":
            state.update(stalled=False, consecutiveFailures=0)
        elif cmd.name == "staging.pause":
            state["stalled"] = True
        elif cmd.name == "staging.freeze":
            state.update(frozen=True, frozenBy="operator")
        elif cmd.name == "staging.unfreeze":
            state.update(frozen=False, frozenBy="", operatorUnfrozenAt=utc_iso(now) if now else "")
        elif cmd.name == "staging.interval":
            state["validationIntervalHours"] = int(cmd.args[0])
        elif cmd.name == "staging.kill-switch":
            on = cmd.args[0] == "on"
            state.update(killSwitch=on, killSwitchReason=cmd.reason if on else "")
        elif cmd.name == "promotion.resume":
            state.update(promotionPaused=False, promotionAttempts=0)
        return state
    return mutate


def _target(cmd: Command) -> str:
    if cmd.name in ("approve-revert", "eject", "lkg.invalidate"):
        return cmd.args[0]
    if cmd.name == "promotion.amend":
        # The PR is attached to the queued request; process-requests audits the accepted amendment.
        return ""
    if cmd.name.startswith("staging.") or cmd.name.startswith("promotion."):
        return STATE_KEY
    return ""


def apply_command(cmd: Command, actor: str, store, now) -> AuditEntry:
    at = utc_iso(now)
    details = {"args": list(cmd.args)}
    if cmd.name in STATE_COMMANDS:
        details["state"] = store.update(STATE_TABLE, STATE_KEY, _mutation(cmd, now), default=PipelineState().to_dict())
    elif cmd.name in OPERATOR_COMMANDS:
        request = {"at": at, "command": cmd.name, "args": list(cmd.args), "reason": cmd.reason,
                   "actor": actor, "status": "pending"}
        details["requestKey"] = store.append(REQUESTS_TABLE, request, at)
    else:
        raise ValueError(f"unknown command {cmd.name}")
    entry = AuditEntry(at=at, actor=actor, action=cmd.name, target=_target(cmd), reason=cmd.reason,
                       source="github-comment", details=details)
    audit.record(store, entry)
    return entry
