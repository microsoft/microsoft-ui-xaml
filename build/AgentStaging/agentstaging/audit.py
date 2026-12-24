"""Append-only audit log of operator commands and automated decisions (WI-57)."""

from datetime import datetime, timezone

from .models import AuditEntry, parse_iso

AUDIT_TABLE = "audit"


def record(store, entry: AuditEntry) -> str:
    return store.append(AUDIT_TABLE, entry.to_dict(), entry.at)


def _utc(value: datetime) -> datetime:
    return value.replace(tzinfo=timezone.utc) if value.tzinfo is None else value.astimezone(timezone.utc)


def export(store, since: datetime, until: datetime) -> list:
    """Entries with since <= at < until, oldest first."""
    since, until = _utc(since), _utc(until)
    rows = []
    for key, stored in store.list(AUDIT_TABLE):
        at = parse_iso(stored.value["at"])
        if since <= at < until:
            rows.append((at, key, stored.value))
    rows.sort(key=lambda row: (row[0], row[1]))
    return [value for _, _, value in rows]
