from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import audit  # noqa: E402
from agentstaging.models import AuditEntry, utc_iso  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402

T0 = datetime(2026, 12, 11, 10, 0, tzinfo=timezone.utc)


class AuditTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = FileStore(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def add(self, minutes, action):
        return audit.record(self.store, AuditEntry(at=utc_iso(T0 + timedelta(minutes=minutes)),
                                                   actor="alice", action=action))

    def test_record_appends_and_returns_key(self):
        key1, key2 = self.add(0, "a"), self.add(0, "b")
        self.assertNotEqual(key1, key2)
        self.assertEqual(self.store.get("audit", key1).value["action"], "a")
        self.assertEqual(len(self.store.list("audit")), 2)

    def test_export_filters_half_open_window_and_sorts(self):
        self.add(30, "late")
        self.add(-5, "before")
        self.add(0, "start")
        self.add(60, "end")
        exported = audit.export(self.store, T0, T0 + timedelta(minutes=60))
        self.assertEqual([e["action"] for e in exported], ["start", "late"])

    def test_export_accepts_naive_utc_bounds(self):
        self.add(0, "a")
        naive = datetime(2026, 12, 11, 10, 0)
        self.assertEqual(len(audit.export(self.store, naive, naive + timedelta(seconds=1))), 1)

    def test_export_empty_store(self):
        self.assertEqual(audit.export(self.store, T0, T0 + timedelta(days=1)), [])


if __name__ == "__main__":
    unittest.main()
