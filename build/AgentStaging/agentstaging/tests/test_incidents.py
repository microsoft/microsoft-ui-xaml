from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import incidents  # noqa: E402
from agentstaging.models import ValidationRun, utc_iso  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402

NOW = datetime(2026, 12, 11, 4, 5, tzinfo=timezone.utc)


def make_run(n=1, sig="Assert X", arch="x64fre"):
    return ValidationRun(runId=f"r{n}", sha=f"s{n}", lkgSha="lkg", result="fail", failureType="test",
                         window=[{"sha": "a", "pr": 11}, {"sha": "b", "pr": 12}],
                         failures=[{"test": "T", "arch": arch, "signature": sig}])


class IncidentTestCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = FileStore(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()


class OpenOrAttachTests(IncidentTestCase):
    def test_create_then_attach_same_cluster(self):
        first = incidents.open_or_attach(self.store, make_run(1), NOW)
        self.assertEqual(first.id, "INC-202612110405-1")
        self.assertEqual((first.kind, first.state, first.suspects), ("staging-break", "open", [11, 12]))
        self.assertEqual(first.clusterKey, "test|x64fre|Assert X")
        again = incidents.open_or_attach(self.store, make_run(2), NOW + timedelta(hours=1))
        self.assertEqual((again.id, again.runId), (first.id, "r2"))
        self.assertEqual(len(self.store.list("incidents")), 1)

    def test_different_cluster_creates_new_id(self):
        incidents.open_or_attach(self.store, make_run(1), NOW)
        other = incidents.open_or_attach(self.store, make_run(2, arch="arm64fre"), NOW)
        self.assertEqual(other.id, "INC-202612110405-2")

    def test_build_and_infra_keys(self):
        build = ValidationRun(runId="b", sha="s", lkgSha="l", result="fail", failureType="build",
                              buildErrors=[{"arch": "arm64fre", "file": "dxaml/a.cpp", "message": "C2065"}])
        infra = ValidationRun(runId="i", sha="s", lkgSha="l", result="fail", failureType="infra",
                              infraReason="pool offline")
        self.assertEqual(incidents.cluster_key(build), "build|arm64fre|dxaml/a.cpp")
        self.assertEqual(incidents.open_or_attach(self.store, infra, NOW).kind, "infra")

    def test_closed_incident_not_reused(self):
        first = incidents.open_or_attach(self.store, make_run(1), NOW)
        incidents.transition(self.store, first.id, "resolved", "t", "fixed", NOW)
        second = incidents.open_or_attach(self.store, make_run(2), NOW)
        self.assertNotEqual(second.id, first.id)


class TransitionTests(IncidentTestCase):
    def test_happy_path_and_history(self):
        inc = incidents.open_or_attach(self.store, make_run(), NOW)
        for state in ("culprit-search", "culprit-confirmed", "revert-pending", "reverting", "resolved"):
            inc = incidents.transition(self.store, inc.id, state, "controller", "step", NOW)
        self.assertEqual(inc.state, "resolved")
        self.assertEqual(inc.resolvedAt, utc_iso(NOW))
        self.assertEqual([h["to"] for h in inc.history][-5:],
                         ["culprit-search", "culprit-confirmed", "revert-pending", "reverting", "resolved"])

    def test_illegal_transitions(self):
        inc = incidents.open_or_attach(self.store, make_run(), NOW)
        with self.assertRaises(ValueError):
            incidents.transition(self.store, inc.id, "culprit-confirmed", "x", "skip the search", NOW)
        with self.assertRaises(ValueError):
            incidents.transition(self.store, inc.id, "bogus", "x", "", NOW)
        incidents.transition(self.store, inc.id, "superseded", "x", "green", NOW)
        with self.assertRaises(ValueError):
            incidents.transition(self.store, inc.id, "culprit-search", "x", "reopen", NOW)
        with self.assertRaises(KeyError):
            incidents.transition(self.store, "INC-missing", "resolved", "x", "", NOW)

    def test_idempotent(self):
        inc = incidents.open_or_attach(self.store, make_run(), NOW)
        a = incidents.transition(self.store, inc.id, "culprit-search", "x", "r", NOW)
        b = incidents.transition(self.store, inc.id, "culprit-search", "x", "dup webhook", NOW)
        self.assertEqual(a.history, b.history)

    def test_cas_conflict_reevaluates_against_fresh_state(self):
        inc = incidents.open_or_attach(self.store, make_run(), NOW)
        store = self.store
        original = store.replace
        raced = []

        def racing_replace(table, key, value, etag):
            if not raced:
                raced.append(True)
                current = store.get(table, key)
                original(table, key, dict(current.value, state="resolved"), current.etag)
            return original(table, key, value, etag)

        store.replace = racing_replace
        with self.assertRaises(ValueError):
            incidents.transition(store, inc.id, "culprit-search", "x", "late", NOW)
        self.assertEqual(store.get("incidents", inc.id).value["state"], "resolved")

    def test_cas_conflict_same_target_is_idempotent(self):
        inc = incidents.open_or_attach(self.store, make_run(), NOW)
        store = self.store
        original = store.replace
        raced = []

        def racing_replace(table, key, value, etag):
            if not raced:
                raced.append(True)
                incidents.transition(store, inc.id, "culprit-search", "other", "won", NOW)
            return original(table, key, value, etag)

        store.replace = racing_replace
        result = incidents.transition(store, inc.id, "culprit-search", "x", "lost", NOW)
        self.assertEqual([h["by"] for h in result.history if h["to"] == "culprit-search"], ["other"])


class ReconcileTests(IncidentTestCase):
    def test_resolves_when_all_reverts_merged(self):
        inc = incidents.open_or_attach(self.store, make_run(), NOW)
        self.store.update("incidents", inc.id, lambda v: dict(
            v, state="reverting", culprits=[11, 12], revertPlan={"revertPr": {"11": 101, "12": 102}}))
        self.assertEqual(incidents.reconcile(self.store, "h", {101}, NOW), [])
        changed = incidents.reconcile(self.store, "h", {101, 102}, NOW)
        self.assertEqual([(c.id, c.state) for c in changed], [(inc.id, "resolved")])
        self.assertEqual(incidents.reconcile(self.store, "h", {101, 102}, NOW), [])

    def test_supersedes_after_later_green(self):
        inc = incidents.open_or_attach(self.store, make_run(), NOW)
        self.assertEqual(incidents.reconcile(self.store, "h", set(), NOW, green_after=utc_iso(NOW)), [])
        later = NOW + timedelta(hours=1)
        changed = incidents.reconcile(self.store, "h", set(), later, green_after=utc_iso(later))
        self.assertEqual([(c.id, c.state) for c in changed], [(inc.id, "superseded")])


if __name__ == "__main__":
    unittest.main()
