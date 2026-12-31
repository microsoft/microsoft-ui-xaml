"""Incident state machine with compare-and-set transitions (WI-41, spec §6 step 6b, §18)."""

from datetime import datetime

from .models import (
    FAILURE_BUILD,
    FAILURE_INFRA,
    INCIDENT_CULPRIT_CONFIRMED,
    INCIDENT_CULPRIT_SEARCH,
    INCIDENT_OPEN,
    INCIDENT_RESOLVED,
    INCIDENT_REVERT_PENDING,
    INCIDENT_REVERTING,
    INCIDENT_SUPERSEDED,
    INCIDENT_UNCONFIRMED,
    Incident,
    ValidationRun,
    parse_iso,
    utc_iso,
)
from .store import ConflictError

TABLE = "incidents"
KIND_STAGING_BREAK = "staging-break"
KIND_INFRA = "infra"
TERMINAL = frozenset({INCIDENT_RESOLVED, INCIDENT_SUPERSEDED})
_CLOSE = {INCIDENT_RESOLVED, INCIDENT_SUPERSEDED}

TRANSITIONS = {
    # REVERT_PENDING/REVERTING are reachable from every open state: the second failure proposes a revert
    # whatever the search state, and an owner can approve a revert or rollback at any time.
    INCIDENT_OPEN: {INCIDENT_CULPRIT_SEARCH, INCIDENT_REVERT_PENDING, INCIDENT_REVERTING} | _CLOSE,
    INCIDENT_CULPRIT_SEARCH: {INCIDENT_CULPRIT_CONFIRMED, INCIDENT_UNCONFIRMED, INCIDENT_REVERT_PENDING,
                              INCIDENT_REVERTING} | _CLOSE,
    INCIDENT_CULPRIT_CONFIRMED: {INCIDENT_UNCONFIRMED, INCIDENT_CULPRIT_SEARCH, INCIDENT_REVERT_PENDING,
                                 INCIDENT_REVERTING} | _CLOSE,
    INCIDENT_UNCONFIRMED: {INCIDENT_CULPRIT_CONFIRMED, INCIDENT_CULPRIT_SEARCH, INCIDENT_REVERT_PENDING,
                           INCIDENT_REVERTING} | _CLOSE,
    INCIDENT_REVERT_PENDING: {INCIDENT_REVERTING} | _CLOSE,
    INCIDENT_REVERTING: set(_CLOSE),
    INCIDENT_RESOLVED: set(),
    INCIDENT_SUPERSEDED: set(),
}


def _as_run(run) -> ValidationRun:
    return run if isinstance(run, ValidationRun) else ValidationRun.from_dict(run)


def cluster_key(run: ValidationRun) -> str:
    """failureType|arch|signature; build breaks use the first error file, infra the reason."""
    run = _as_run(run)
    failure_type = run.failureType or ""
    arch, signature = "", ""
    if failure_type == FAILURE_BUILD and run.buildErrors:
        first = run.buildErrors[0]
        arch, signature = first.get("arch", ""), first.get("file", "")
    elif failure_type == FAILURE_INFRA:
        signature = run.infraReason
    elif run.failures:
        first = run.failures[0]
        first = first if isinstance(first, dict) else first.to_dict()
        arch = first.get("arch", "")
        signature = first.get("signature") or first.get("test", "")
    return f"{failure_type}|{arch}|{signature}"


def _entry(now, from_state, to_state, by, reason):
    return {"at": utc_iso(now), "from": from_state, "to": to_state, "by": by, "reason": reason}


# Probe results re-evaluate the verdict until a revert starts: a later result can confirm, clear or move it.
VERDICT_STATES = frozenset({INCIDENT_CULPRIT_SEARCH, INCIDENT_CULPRIT_CONFIRMED, INCIDENT_UNCONFIRMED})


def apply_verdict(value, state, culprits, by, reason, now):
    """Returns the incident record with `culprits` and the search state set together, for use inside one
    compare-and-set. Before a revert is pending the state follows the verdict (culprit-search while probing,
    culprit-confirmed or unconfirmed when done); afterwards only the culprits change, which /approve-revert reads."""
    value = dict(value, culprits=list(culprits))
    history = list(value.get("history", []))
    current = value.get("state")
    if current == INCIDENT_OPEN:
        history.append(_entry(now, current, INCIDENT_CULPRIT_SEARCH, by, "probe results"))
        current = INCIDENT_CULPRIT_SEARCH
    if current in VERDICT_STATES:
        # A finished verdict can change its reason without changing state (e.g. a later LKG probe shows the failure is
        # pre-existing): that is recorded too.
        new_reason = state != INCIDENT_CULPRIT_SEARCH and (not history or history[-1].get("reason") != reason)
        if current != state or new_reason:
            history.append(_entry(now, current, state, by, reason))
        value["state"] = state
    value["history"] = history
    return value


def _open_incidents(store):
    return [Incident.from_dict(s.value) for _, s in store.list(TABLE) if s.value.get("state") not in TERMINAL]


def open_or_attach(store, run: ValidationRun, now: datetime) -> Incident:
    run = _as_run(run)
    key = cluster_key(run)
    for incident in _open_incidents(store):
        if incident.clusterKey != key:
            continue

        def attach(value):
            if value["state"] in TERMINAL:
                raise ConflictError("closed while attaching")
            if value.get("runId") != run.runId:
                value["history"].append(_entry(now, value["state"], value["state"], "controller",
                                               f"attached run {run.runId}"))
                value.update(runId=run.runId, sha=run.sha)
            return value

        try:
            return Incident.from_dict(store.update(TABLE, incident.id, attach))
        except ConflictError:
            continue
    prefix = f"INC-{now.strftime('%Y%m%d%H%M')}-"
    n = len(store.list(TABLE, prefix)) + 1
    while True:
        incident = Incident(
            id=f"{prefix}{n}",
            kind=KIND_INFRA if run.failureType == FAILURE_INFRA else KIND_STAGING_BREAK,
            state=INCIDENT_OPEN,
            openedAt=utc_iso(now),
            runId=run.runId,
            sha=run.sha,
            failureType=run.failureType or "",
            clusterKey=key,
            suspects=[c["pr"] for c in run.window if isinstance(c, dict) and "pr" in c],
            history=[_entry(now, "", INCIDENT_OPEN, "controller", f"run {run.runId} failed")],
        )
        try:
            store.create(TABLE, incident.id, incident.to_dict())
            return incident
        except ConflictError:
            n += 1


def transition(store, incident_id: str, to_state: str, by: str, reason: str, now: datetime, guard=None) -> Incident:
    """Compare-and-set state change. `guard(value)` runs inside the compare-and-set, also when the incident is already
    in `to_state` (another worker got there first), and returns an error message to refuse (for example, the verdict a
    revert plan was built from has since changed)."""
    if to_state not in TRANSITIONS:
        raise ValueError(f"unknown incident state {to_state!r}")
    current = store.get(TABLE, incident_id)
    if current is None:
        raise KeyError(f"{TABLE}/{incident_id}")

    def check(value):
        refusal = guard(value) if guard else None
        if refusal:
            raise ValueError(f"{incident_id}: {refusal}")

    if current.value.get("state") == to_state:
        check(current.value)
        return Incident.from_dict(current.value)

    def mutate(value):
        from_state = value["state"]
        if from_state == to_state:
            check(value)
            return value
        if to_state not in TRANSITIONS.get(from_state, set()):
            raise ValueError(f"{incident_id}: illegal transition {from_state} -> {to_state}")
        check(value)
        value["state"] = to_state
        value.setdefault("history", []).append(_entry(now, from_state, to_state, by, reason))
        if to_state in TERMINAL:
            value["resolvedAt"] = utc_iso(now)
        return value

    return Incident.from_dict(store.update(TABLE, incident_id, mutate))


def _revert_prs(incident: Incident) -> set:
    raw = (incident.revertPlan or {}).get("revertPr")
    if raw is None:
        return set()
    if isinstance(raw, dict):
        return {int(v) for v in raw.values() if v is not None}
    if isinstance(raw, (list, tuple, set)):
        return {int(v) for v in raw}
    return {int(raw)}


def _last_activity(incident: Incident) -> datetime:
    times = [incident.openedAt] + [h.get("at", "") for h in incident.history]
    return max(parse_iso(t) for t in times if t)


def reconcile(store, head_sha: str, merged_prs, now: datetime, green_after=None) -> list:
    """Resolve incidents whose revert PRs merged; supersede incidents older than a later green run."""
    merged = {int(p) for p in merged_prs or ()}
    green = parse_iso(green_after) if isinstance(green_after, str) and green_after else green_after
    changed = []
    for incident in _open_incidents(store):
        reverts = _revert_prs(incident)
        try:
            if incident.culprits and reverts and reverts <= merged:
                changed.append(transition(store, incident.id, INCIDENT_RESOLVED, "reconciler",
                                          f"revert PR(s) {sorted(reverts)} merged; head {head_sha}", now))
            elif green is not None and green > _last_activity(incident):
                changed.append(transition(store, incident.id, INCIDENT_SUPERSEDED, "reconciler",
                                          f"green run at {utc_iso(green)}; head {head_sha}", now))
        except ValueError:
            continue
    return changed
