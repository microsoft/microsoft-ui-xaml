from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import config, promotion  # noqa: E402
from agentstaging.executor import Executor, STATUS_MARKER, UnknownActionError  # noqa: E402
from agentstaging.models import LkgRecord, PipelineState, utc_iso  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402

NOW = datetime(2026, 12, 11, 4, 0, tzinfo=timezone.utc)


class Recorder:
    def __init__(self):
        self.calls = []

    def __getattr__(self, name):
        def call(*args, **kwargs):
            self.calls.append((name, args, kwargs))
            if name in ("create_work_item", "create_pr"):
                return {"id": 900, "number": 900}
            if name == "get_pr":
                return {"head": {"sha": "abc"}, "merge_commit_sha": "m1"}
            return {}
        return call

    def names(self):
        return [c[0] for c in self.calls]


class ExecutorTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = FileStore(self.tmp.name)
        self.github, self.ado, self.teams = Recorder(), Recorder(), Recorder()
        self.executor = Executor(False, self.github, self.ado, self.teams, self.store, config.load_owners(), NOW,
                                 {"culprit": 7}, log=lambda *_: None)
        self.store.create("promotions", "promote/20261211-0230", {"pr": 55, "state": "open", "lkgSha": "s2"})

    def tearDown(self):
        self.tmp.cleanup()

    def test_every_promotion_failure_action_has_a_handler(self):
        record = {"pr": 55, "attempts": 0, "lkgSha": "s2"}
        for kind in ("infra", "pre-existing-on-main", "batch-caused", "flaky"):
            _, actions = promotion.on_promotion_failure(dict(record), kind, NOW)
            self.executor.run(actions)
        _, actions = promotion.on_promotion_failure(dict(record, attempts=2), "batch-caused", NOW)
        self.executor.run(actions)
        self.assertTrue(PipelineState.from_dict(self.store.get("state", "pipeline").value).promotionPaused)

    def test_queue_actions_are_not_repeated_for_the_same_action(self):
        seen = {}

        class Ado(Recorder):
            def list_builds_since(self, definition, min_time, top=1000):
                seen["since"] = min_time
                return [{"id": 5, "templateParameters": {"incidentId": "INC-9", "actionKey": "r1:3"}}]

        self.executor.ado = Ado()
        action = {"type": "culprit-search", "incident": "INC-9", "runId": "r1", "actionKey": "r1:3",
                  "actionAt": "2026-12-19T01:00:00Z"}
        self.executor.run([action])
        self.assertNotIn("queue_build", self.executor.ado.names())
        self.assertEqual(seen["since"], "2026-12-19T01:00:00Z")
        # A later action for the same incident (say a new auto-revert after a failed one) still queues.
        self.executor.run([dict(action, actionKey="r2:3")])
        queued = [c for c in self.executor.ado.calls if c[0] == "queue_build"]
        self.assertEqual(queued[0][1][2]["actionKey"], "r2:3")

    def test_lkg_tag_that_already_exists_on_the_same_commit_is_accepted(self):
        class Github(Recorder):
            def create_ref(self, ref, sha):
                self.calls.append(("create_ref", (ref, sha), {}))
                if ref.startswith("refs/tags/staging-lkg/2"):
                    raise RuntimeError("Reference already exists")

            def get_ref(self, ref):
                return {"object": {"sha": "abc"}}

        github = Github()
        self.executor.github = github
        self.executor.run([{"type": "tag-lkg", "tag": "staging-lkg/20261219-0100", "sha": "abc"}])
        self.assertIn("update_ref", github.names())
        with self.assertRaises(RuntimeError):
            self.executor.run([{"type": "tag-lkg", "tag": "staging-lkg/20261219-0100", "sha": "other"}])

    def test_unknown_action_is_rejected(self):
        with self.assertRaises(UnknownActionError):
            self.executor.run([{"type": "push-to-promotion-pr"}])

    def test_ado_task_is_created_once_then_updated(self):
        self.executor.owners = dict(self.executor.owners, failurePolicy={"createAdoTaskOnFailure": True})
        action = {"type": "create-ado-task", "key": "INC-1", "tags": ["staging-break", "product"], "runId": "1"}
        self.executor.run([action, dict(action)])
        self.assertEqual(self.ado.names(), ["create_work_item", "update_work_item"])

    def test_teams_only_policy_skips_ado_tasks(self):
        self.executor.owners = dict(self.executor.owners, failurePolicy={"createAdoTaskOnFailure": False})
        self.executor.run([{"type": "create-ado-task", "key": "INC-2", "tags": ["staging-break"], "runId": "2"}])
        self.assertEqual(self.ado.names(), [])
        self.assertIsNone(self.store.get("adotasks", "INC-2"))

    def test_rerun_counts_are_recorded_on_the_promotion(self):
        self.executor.run([{"type": "rerun-failed-jobs", "pr": 55, "buildId": 1234}] * 2)
        self.assertEqual(self.store.get("promotions", "promote/20261211-0230").value["reruns"], {"1234": 2})

    def test_status_comment_is_upserted_with_marker(self):
        self.executor.run([{"type": "update-status-comment", "pr": 55, "summary": "Approvals 1/2."}])
        name, args, _ = self.github.calls[-1]
        self.assertEqual(name, "upsert_marked_comment")
        self.assertEqual(args[1], STATUS_MARKER)

    def test_mark_lkgs_not_promotable_from_promoted_lkg(self):
        for i, sha in enumerate(("s1", "s2", "s3")):
            self.store.create("lkg", f"staging-lkg/2026121{i}-0000", LkgRecord(
                sha=sha, tag=f"staging-lkg/2026121{i}-0000", runId=str(i),
                createdAt=utc_iso(NOW + timedelta(hours=i))).to_dict())
        self.executor.run([{"type": "mark-lkgs-not-promotable", "pr": 55, "fromLkgSha": "s2"}])
        flags = {s.value["sha"]: s.value["promotable"] for _, s in self.store.list("lkg")}
        self.assertEqual(flags, {"s1": True, "s2": False, "s3": False})

    def test_revert_needs_approval_by_default(self):
        self.executor.run([{"type": "revert", "incident": None, "approvalRequired": True, "pr": 10}])
        self.assertIn("post_card", self.teams.names())
        self.assertNotIn("queue_build", self.ado.names())

    def test_culprit_search_queues_pipeline(self):
        self.executor.run([{"type": "culprit-search", "incident": "INC-1", "lkgSha": "s1"}])
        self.assertEqual(self.ado.calls[-1][0], "queue_build")
        self.assertEqual(self.ado.calls[-1][1][0], 7)

    def test_batch_caused_promotion_cleanup_does_not_depend_on_culprit_queueing(self):
        class Ado(Recorder):
            def queue_build(self, *args):
                raise RuntimeError("400: required template parameters missing")

        self.executor.ado = Ado()
        self.store.create("lkg", "staging-lkg/20261211-0000", LkgRecord(
            sha="s2", tag="staging-lkg/20261211-0000", runId="2", createdAt=utc_iso(NOW)).to_dict())
        _, actions = promotion.on_promotion_failure({"pr": 55, "attempts": 0, "lkgSha": "s2"}, "batch-caused", NOW)
        self.executor.run(actions)
        self.assertIn("close_pr", self.github.names())
        self.assertEqual(self.store.get("promotions", "promote/20261211-0230").value["state"], "closed")
        self.assertFalse(self.store.get("lkg", "staging-lkg/20261211-0000").value["promotable"])

    def test_dry_run_sends_nothing_but_updates_scratch_state(self):
        dry = Executor(True, self.github, self.ado, self.teams, self.store, {}, NOW, log=lambda *_: None)
        dry.run([{"type": "merge", "pr": 55, "sha": "abc"}, {"type": "freeze"}])
        self.assertEqual(self.github.calls, [])
        self.assertTrue(PipelineState.from_dict(self.store.get("state", "pipeline").value).frozen)


    def test_monitor_merge_action_executes(self):
        from agentstaging import monitor

        pr = {"number": 55, "approvals": ["a", "b"], "requiredApprovals": 2, "mergeable": True, "headSha": "h1",
              "mergeCommitSha": "m1", "expectedHeadSha": "h1", "openedAt": utc_iso(NOW), "unresolvedThreads": 0,
              "checks": {"WinUI-GitHub-PR (OneBranch)": "success"}}
        self.executor.run(monitor.monitor_step(pr, [], {"pr": 55}, NOW))
        self.assertIn(("create_comment", (55, "/azp run")), [c[:2] for c in self.github.calls])
        self.assertFalse([c for c in self.github.calls if c[0] == "merge_pr"])
        record = self.store.get("promotions", "promote/20261211-0230").value
        self.assertEqual(record["validationRequestedFor"], "m1")
        run = {"id": 7, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}
        self.executor.run(monitor.monitor_step(pr, [run], record, NOW))
        merge = [c for c in self.github.calls if c[0] == "merge_pr"]
        self.assertEqual(merge[0][1], (55, "h1", "merge"))

    def test_candidate_bound_actions_skip_when_main_moved(self):
        self.executor.run([{"type": "merge", "pr": 55, "method": "merge", "candidate": "m0", "expectedHeadSha": "h1"},
                           {"type": "rerun-failed-jobs", "pr": 55, "buildId": 3, "candidate": "m0"}])
        self.assertNotIn("merge_pr", self.github.names())
        self.assertNotIn("retry_build_failed_jobs", self.ado.names())

    def test_validation_request_records_attempt_and_time(self):
        self.executor.run([{"type": "request-pr-validation", "pr": 55, "candidate": "m1", "attempt": 2}])
        record = self.store.get("promotions", "promote/20261211-0230").value
        self.assertEqual((record["validationRequestedFor"], record["validationRequests"], record["validationRequestedAt"]),
                         ("m1", 2, utc_iso(NOW)))

    def test_classified_build_is_not_reclassified(self):
        from agentstaging import monitor

        run = {"id": 101, "result": "failed", "attempt": 1, "sourceVersion": "m1",
               "jobs": [{"name": "Build x86", "result": "failed", "kind": "build"}]}
        pr = {"number": 55, "approvals": [], "headSha": "h", "mergeCommitSha": "m1", "expectedHeadSha": "h",
              "openedAt": utc_iso(NOW), "checks": {}}
        for _ in range(3):
            record = self.store.get("promotions", "promote/20261211-0230").value
            self.executor.run(monitor.monitor_step(pr, [run], record, NOW))
        record = self.store.get("promotions", "promote/20261211-0230").value
        self.assertEqual(record["classified"], ["101:1:failed"])

    def test_culprit_search_moves_incident_and_revert_can_follow(self):
        from agentstaging.models import Incident

        self.store.create("incidents", "INC-9", Incident(id="INC-9", kind="staging-break", state="open",
                                                         openedAt=utc_iso(NOW)).to_dict())
        self.executor.run([{"type": "culprit-search", "incident": "INC-9"},
                           {"type": "revert", "incident": "INC-9", "approvalRequired": True}])
        self.assertEqual(self.store.get("incidents", "INC-9").value["state"], "revert-pending")


    def test_squash_merge_is_counted_and_branch_update_executes(self):
        self.executor.run([{"type": "merge", "pr": 7, "sha": "abc", "method": "squash"},
                           {"type": "update-branch", "pr": 8, "sha": "def"}])
        self.assertEqual(len(self.store.list("merges", NOW.strftime("%Y-%m-%d"))), 1)
        self.assertEqual([c[0] for c in self.github.calls[-2:]], ["merge_pr", "update_branch"])


if __name__ == "__main__":
    unittest.main()
