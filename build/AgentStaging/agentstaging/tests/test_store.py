import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.store import ConflictError, FileStore, open_store  # noqa: E402
from agentstaging.models import Incident, PipelineState  # noqa: E402


class FileStoreTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = FileStore(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def test_create_then_get(self):
        self.store.create("state", "pipeline", {"a": 1})
        self.assertEqual(self.store.get("state", "pipeline").value, {"a": 1})

    def test_create_twice_conflicts(self):
        self.store.create("state", "pipeline", {"a": 1})
        with self.assertRaises(ConflictError):
            self.store.create("state", "pipeline", {"a": 2})

    def test_replace_with_stale_etag_conflicts(self):
        self.store.create("state", "k", {"a": 1})
        stale = self.store.get("state", "k").etag
        self.store.replace("state", "k", {"a": 2}, stale)
        with self.assertRaises(ConflictError):
            self.store.replace("state", "k", {"a": 3}, stale)
        self.assertEqual(self.store.get("state", "k").value, {"a": 2})

    def test_update_retries_and_creates_default(self):
        value = self.store.update("state", "pipeline", lambda v: dict(v, n=v["n"] + 1), default={"n": 0})
        self.assertEqual(value, {"n": 1})

    def test_concurrent_updates_do_not_lose_writes(self):
        self.store.create("state", "counter", {"n": 0})

        def bump():
            for _ in range(10):
                self.store.update("state", "counter", lambda v: dict(v, n=v["n"] + 1), retries=100)

        threads = [threading.Thread(target=bump) for _ in range(4)]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        self.assertEqual(self.store.get("state", "counter").value["n"], 40)

    def test_list_filters_by_prefix_and_sorts(self):
        self.store.create("lkg", "20261211-0900", {"x": 1})
        self.store.create("lkg", "20261211-0800", {"x": 2})
        self.store.create("lkg", "other", {"x": 3})
        self.assertEqual([k for k, _ in self.store.list("lkg", "2026")], ["20261211-0800", "20261211-0900"])

    def test_append_keys_are_unique_and_ordered(self):
        k1 = self.store.append("audit", {"i": 1}, "2026-12-11T10:00:00Z")
        k2 = self.store.append("audit", {"i": 2}, "2026-12-11T10:00:01Z")
        self.assertLess(k1, k2)
        self.assertEqual(len(self.store.list("audit")), 2)

    def test_keys_with_slashes_are_safe(self):
        self.store.create("lkg", "staging-lkg/20261211-0900", {"x": 1})
        self.assertIsNotNone(self.store.get("lkg", "staging-lkg/20261211-0900"))


class AzureTableChunkingTests(unittest.TestCase):
    """A Table string property holds at most 64 KiB; large records span Data, Data1, ..."""

    def setUp(self):
        from unittest import mock
        from agentstaging import store as store_module

        self.sent = []

        class Response:
            def __init__(self, body):
                self.status, self.headers, self._body = 200, {"ETag": "e1"}, body

            def __enter__(self):
                return self

            def __exit__(self, *_):
                return False

            def read(self):
                return self._body.encode()

        def urlopen(request, timeout=None):
            if request.get_method() == "GET":
                return Response(json.dumps(self.sent[-1]))
            self.sent.append(json.loads(request.data))
            return Response("")

        patcher = mock.patch.object(store_module.urllib.request, "urlopen", side_effect=urlopen)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.store = store_module.AzureTableStore("acct", "tbl", lambda: "token")

    def test_large_record_round_trips_within_the_property_limit(self):
        value = {"window": [{"sha": f"{i:040d}", "files": [f"src/file{i}_{j}.cpp" for j in range(20)]}
                            for i in range(150)]}
        self.store.create("runs", "1", value)
        entity = self.sent[-1]
        data_props = [k for k in entity if k.startswith("Data")]
        self.assertGreater(len(data_props), 1)
        self.assertTrue(all(len(entity[k].encode("utf-16-le")) <= 64 * 1024 for k in data_props))
        self.assertEqual(self.store.get("runs", "1").value, value)

    def test_small_record_uses_a_single_property(self):
        self.store.create("state", "pipeline", {"frozen": False})
        self.assertEqual([k for k in self.sent[-1] if k.startswith("Data")], ["Data"])

    def test_record_beyond_the_entity_limit_is_rejected(self):
        # 18 chunks of 30,000 characters is already over 1 MiB in UTF-16, well under any chunk-count cap.
        with self.assertRaises(ValueError):
            self.store.create("runs", "2", {"blob": "x" * (18 * 30000)})
        self.assertEqual(self.sent, [])
        self.store.create("runs", "3", {"blob": "x" * (16 * 30000)})
        self.assertLessEqual(self.store._entity_bytes(self.sent[-1]), 1024 * 1024)


class AzureKeyEncodingTests(unittest.TestCase):
    def test_forbidden_characters_round_trip(self):
        from agentstaging.store import decode_table_key, encode_table_key

        for key in ("staging-lkg/20261211-0800", "promote/x", "a~b", "a\\b#c?d", "~s"):
            encoded = encode_table_key(key)
            self.assertFalse(set("/\\#?") & set(encoded), encoded)
            self.assertEqual(decode_table_key(encoded), key)

    def test_prefix_is_preserved(self):
        from agentstaging.store import encode_table_key

        self.assertTrue(encode_table_key("staging-lkg/2026").startswith("staging-lkg~s2026"))
        self.assertTrue(encode_table_key("staging-lkg/20261211").startswith(encode_table_key("staging-lkg/2026")))


class SnapshotTests(unittest.TestCase):
    def test_snapshot_isolates_writes(self):
        from agentstaging.store import snapshot

        with tempfile.TemporaryDirectory() as a, tempfile.TemporaryDirectory() as b:
            real = FileStore(a)
            real.create("state", "pipeline", {"n": 1})
            scratch = snapshot(real, b)
            scratch.update("state", "pipeline", lambda v: dict(v, n=2))
            self.assertEqual(real.get("state", "pipeline").value, {"n": 1})
            self.assertEqual(scratch.get("state", "pipeline").value, {"n": 2})


class OpenStoreTests(unittest.TestCase):
    def test_file_spec(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.assertIsInstance(open_store(f"file:{tmp}"), FileStore)

    def test_azuretable_requires_token(self):
        with self.assertRaises(ValueError):
            open_store("azuretable:acct/tbl")

    def test_unknown_spec(self):
        with self.assertRaises(ValueError):
            open_store("s3:bucket")


class RotationTests(unittest.TestCase):
    def test_current_owner_uses_ist_date(self):
        from datetime import datetime, timezone
        from agentstaging.config import current_pipeline_owner

        owners = {"namedContact": "lead", "rotation": [{"start": "2026-12-14", "owner": "a"},
                                                       {"start": "2026-12-21", "owner": "b"}]}
        self.assertEqual(current_pipeline_owner(owners, datetime(2026, 12, 13, 12, tzinfo=timezone.utc)), "lead")
        # 2026-12-20 19:00 UTC is already 2026-12-21 in IST.
        self.assertEqual(current_pipeline_owner(owners, datetime(2026, 12, 20, 19, tzinfo=timezone.utc)), "b")
        self.assertEqual(current_pipeline_owner(owners, datetime(2026, 12, 15, tzinfo=timezone.utc)), "a")


class ModelRoundTripTests(unittest.TestCase):
    def test_round_trip_ignores_unknown_keys(self):
        state = PipelineState(consecutiveFailures=2, frozen=True)
        data = dict(state.to_dict(), futureField=1)
        self.assertEqual(PipelineState.from_dict(data), state)

    def test_incident_json_serializable(self):
        incident = Incident(id="INC-1", kind="staging-break", state="open", openedAt="2026-12-11T10:00:00Z")
        self.assertEqual(Incident.from_dict(json.loads(json.dumps(incident.to_dict()))), incident)


if __name__ == "__main__":
    unittest.main()
