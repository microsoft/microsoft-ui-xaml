from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.monitor import monitor_step  # noqa: E402

OPENED = datetime(2026, 12, 11, 2, 30, tzinfo=timezone.utc)


def pr(**overrides):
    base = {
        "number": 9,
        "approvals": [],
        "requiredApprovals": 2,
        "mergeable": True,
        "headSha": "h1",
        "mergeCommitSha": "m1",
        "expectedHeadSha": "h1",
        "openedAt": "2026-12-11T02:30:00Z",
        "checks": {"WinUI-GitHub-PR": "pending"},
    }
    base.update(overrides)
    return base


def failed_run(attempt=1, jobs=None):
    return {"id": 77, "result": "failed", "attempt": attempt, "sourceVersion": "m1",
            "jobs": jobs or [{"name": "Test x86", "kind": "test", "result": "failed", "failedTests": ["T1"]}]}


def types(actions):
    return [a["type"] for a in actions]


class MonitorTests(unittest.TestCase):
    def test_stale_head_alerts_and_stops(self):
        actions = monitor_step(pr(headSha="evil"), [failed_run()], {}, OPENED)
        t = types(actions)
        self.assertIn("notify", t)
        self.assertIn("stop-monitoring", t)
        self.assertNotIn("rerun-failed-jobs", t)
        self.assertNotIn("merge", t)
        self.assertEqual(t[-1], "update-status-comment")

    def test_reruns_failed_test_jobs_up_to_twice(self):
        actions = monitor_step(pr(), [failed_run()], {}, OPENED)
        rerun = next(a for a in actions if a["type"] == "rerun-failed-jobs")
        self.assertEqual((rerun["buildId"], rerun["jobs"]), (77, ["Test x86"]))
        actions = monitor_step(pr(), [failed_run(attempt=2)], {"reruns": {"77": 1}}, OPENED)
        self.assertIn("rerun-failed-jobs", types(actions))

    def test_build_failures_are_never_rerun(self):
        run = failed_run(jobs=[{"name": "Build x86chk", "kind": "build", "result": "failed"}])
        actions = monitor_step(pr(), [run], {}, OPENED)
        self.assertNotIn("rerun-failed-jobs", types(actions))
        self.assertIn("create-or-update-ado-task", types(actions))

    def test_third_failure_classifies_and_handles(self):
        record = {"reruns": {"77": 2}, "mainStatus": {"failingTests": [], "green": True}}
        actions = monitor_step(pr(), [failed_run(attempt=3)], record, OPENED)
        t = types(actions)
        self.assertNotIn("rerun-failed-jobs", t)
        self.assertIn("culprit-search", t)
        update = next(a for a in actions if a["type"] == "update-promotion-record")
        self.assertEqual(update["classification"], "batch-caused")
        self.assertEqual(update["record"]["attempts"], 1)

    def test_already_classified_build_is_not_handled_twice(self):
        record = {"reruns": {"77": 2}, "classified": ["77:3:failed"]}
        actions = monitor_step(pr(), [failed_run(attempt=3)], record, OPENED)
        self.assertNotIn("update-promotion-record", types(actions))

    def test_failure_of_a_later_attempt_of_a_classified_build_is_handled(self):
        # An infra failure was classified, then an in-place retry (same build id) failed on product code.
        record = {"reruns": {"77": 2}, "classified": ["77:3:failed"],
                  "mainStatus": {"failingTests": [], "green": True}}
        build_break = [{"name": "Build x86", "kind": "build", "result": "failed"}]
        actions = monitor_step(pr(), [failed_run(attempt=4, jobs=build_break)], record, OPENED)
        update = next(a for a in actions if a["type"] == "update-promotion-record")
        self.assertEqual((update["failureKey"], update["classification"]), ("77:4:failed", "batch-caused"))
        self.assertIn("culprit-search", types(actions))
        retrying = dict(failed_run(attempt=4, jobs=build_break), status="inProgress")
        self.assertNotIn("update-promotion-record", types(monitor_step(pr(), [retrying], record, OPENED)))

    def test_skipped_checks_do_not_block_merge(self):
        good = [{"id": 77, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}]
        checks = {"WinUI-GitHub-PR": "success", "staging-merge-gate": "skipped"}
        self.assertIn("merge", types(monitor_step(pr(approvals=["a", "b"], checks=checks), good, {}, OPENED)))
        only_skipped = pr(approvals=["a", "b"], checks={"staging-merge-gate": "skipped"})
        self.assertNotIn("merge", types(monitor_step(only_skipped, good, {}, OPENED)))
        failing = pr(approvals=["a", "b"], checks=dict(checks, other="failure"))
        self.assertNotIn("merge", types(monitor_step(failing, good, {}, OPENED)))

    def test_reviewer_reminder_and_escalation(self):
        self.assertNotIn("remind-reviewers", types(monitor_step(pr(), [], {}, OPENED + timedelta(hours=7))))
        self.assertIn("remind-reviewers", types(monitor_step(pr(), [], {}, OPENED + timedelta(hours=8))))
        self.assertNotIn("remind-reviewers",
                         types(monitor_step(pr(), [], {"reminded": True}, OPENED + timedelta(hours=9))))
        later = monitor_step(pr(), [], {"reminded": True}, OPENED + timedelta(hours=24))
        self.assertIn("escalate", types(later))
        self.assertNotIn("escalate", types(monitor_step(pr(approvals=["a", "b"]), [], {}, OPENED + timedelta(hours=30))))

    def test_merge_when_all_green_and_approved(self):
        ok = pr(approvals=["a", "B"], checks={"WinUI-GitHub-PR": "success", "area-expert-signoff": "success"},
                mergeCommitSha="m1")
        run = {"id": 77, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "attempt": 1, "jobs": []}
        actions = monitor_step(ok, [run], {}, OPENED)
        merge = next(a for a in actions if a["type"] == "merge")
        self.assertEqual((merge["method"], merge["expectedHeadSha"]), ("merge", "h1"))

    def test_merge_requires_completed_success_for_live_merge_candidate(self):
        ok = pr(approvals=["a", "b"], checks={"c": "success"}, mergeCommitSha="m2")
        missing = monitor_step(ok, [], {}, OPENED)
        self.assertNotIn("merge", types(missing))
        request = next(a for a in missing if a["type"] == "request-pr-validation")
        self.assertEqual(request["candidate"], "m2")
        self.assertNotIn("request-pr-validation", types(monitor_step(
            ok, [], {"validationRequestedFor": "m2", "validationRequestedAt": "2026-12-11T02:30:00Z"}, OPENED)))
        running = {"id": 78, "result": "inProgress", "status": "inProgress", "sourceVersion": "m2", "jobs": []}
        self.assertNotIn("merge", types(monitor_step(ok, [running], {}, OPENED)))
        stale = {"id": 79, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}
        actions = monitor_step(ok, [stale], {"validationRequestedFor": "m1"}, OPENED)
        self.assertNotIn("merge", types(actions))
        self.assertIn("request-pr-validation", types(actions))
        no_candidate = pr(approvals=["a", "b"], checks={"c": "success"})
        unknown = {"id": 80, "result": "succeeded", "status": "completed", "sourceVersion": "m2", "jobs": []}
        self.assertNotIn("merge", types(monitor_step(no_candidate, [unknown], {}, OPENED)))

    def test_stale_failed_run_is_not_rerun_after_main_moves(self):
        stale = dict(failed_run(), sourceVersion="m1")
        actions = monitor_step(pr(mergeCommitSha="m2"), [stale], {}, OPENED)
        self.assertNotIn("rerun-failed-jobs", types(actions))
        self.assertIn("request-pr-validation", types(actions))

    def test_no_merge_without_two_distinct_approvals_or_green_checks(self):
        good = [{"id": 77, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}]
        self.assertIn("merge", types(monitor_step(pr(approvals=["a", "b"], checks={"c": "success"}), good, {}, OPENED)))
        one = pr(approvals=["a", "A"], checks={"c": "success"})
        self.assertNotIn("merge", types(monitor_step(one, good, {}, OPENED)))
        red = pr(approvals=["a", "b"], checks={"c": "success", "d": "failure"})
        self.assertNotIn("merge", types(monitor_step(red, good, {}, OPENED)))

    def test_no_run_based_action_without_a_merge_candidate(self):
        actions = monitor_step(pr(mergeCommitSha=""), [failed_run()], {}, OPENED)
        self.assertFalse({"rerun-failed-jobs", "update-promotion-record", "request-pr-validation", "merge"}
                         & set(types(actions)))

    def test_failure_actions_are_bound_to_the_failed_candidate(self):
        actions = monitor_step(pr(), [failed_run()], {}, OPENED)
        rerun = next(a for a in actions if a["type"] == "rerun-failed-jobs")
        self.assertEqual(rerun["candidate"], "m1")

    def test_validation_request_retries_then_notifies_owner(self):
        asked = {"validationRequestedFor": "m1", "validationRequests": 1,
                 "validationRequestedAt": "2026-12-11T02:30:00Z"}
        self.assertNotIn("request-pr-validation", types(monitor_step(pr(), [], asked, OPENED + timedelta(minutes=29))))
        retry = next(a for a in monitor_step(pr(), [], asked, OPENED + timedelta(minutes=30))
                     if a["type"] == "request-pr-validation")
        self.assertEqual(retry["attempt"], 2)
        exhausted = dict(asked, validationRequests=3)
        actions = monitor_step(pr(), [], exhausted, OPENED + timedelta(minutes=30))
        self.assertNotIn("request-pr-validation", types(actions))
        notify = next(a for a in actions if a["type"] == "notify")
        self.assertEqual((notify["reason"], notify["recipients"]), ("pr-validation-not-queued", ["pipeline-owner"]))
        self.assertIn("record-validation-escalation", types(actions))
        quiet = monitor_step(pr(), [], dict(exhausted, validationEscalatedFor="m1"), OPENED + timedelta(hours=2))
        self.assertNotIn("notify", types(quiet))

    def test_never_pushes_and_always_updates_status(self):
        scenarios = [
            monitor_step(pr(), [], {}, OPENED),
            monitor_step(pr(), [failed_run()], {}, OPENED),
            monitor_step(pr(headSha="x"), [], {}, OPENED),
        ]
        for actions in scenarios:
            self.assertFalse(any("push" in a["type"] for a in actions))
            status = [a for a in actions if a["type"] == "update-status-comment"]
            self.assertEqual(len(status), 1)
            self.assertTrue(status[0]["summary"])


if __name__ == "__main__":
    unittest.main()
