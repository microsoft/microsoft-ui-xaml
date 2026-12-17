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
        "expectedHeadSha": "h1",
        "openedAt": "2026-12-11T02:30:00Z",
        "checks": {"WinUI-GitHub-PR": "pending"},
    }
    base.update(overrides)
    return base


def failed_run(attempt=1, jobs=None):
    return {"id": 77, "result": "failed", "attempt": attempt,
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
        record = {"reruns": {"77": 2}, "classified": [77]}
        actions = monitor_step(pr(), [failed_run(attempt=3)], record, OPENED)
        self.assertNotIn("update-promotion-record", types(actions))

    def test_reviewer_reminder_and_escalation(self):
        self.assertNotIn("remind-reviewers", types(monitor_step(pr(), [], {}, OPENED + timedelta(hours=7))))
        self.assertIn("remind-reviewers", types(monitor_step(pr(), [], {}, OPENED + timedelta(hours=8))))
        self.assertNotIn("remind-reviewers",
                         types(monitor_step(pr(), [], {"reminded": True}, OPENED + timedelta(hours=9))))
        later = monitor_step(pr(), [], {"reminded": True}, OPENED + timedelta(hours=24))
        self.assertIn("escalate", types(later))
        self.assertNotIn("escalate", types(monitor_step(pr(approvals=["a", "b"]), [], {}, OPENED + timedelta(hours=30))))

    def test_merge_when_all_green_and_approved(self):
        ok = pr(approvals=["a", "B"], checks={"WinUI-GitHub-PR": "success", "area-expert-signoff": "success"})
        actions = monitor_step(ok, [{"id": 77, "result": "succeeded", "attempt": 1, "jobs": []}], {}, OPENED)
        merge = next(a for a in actions if a["type"] == "push-merge")
        self.assertEqual(merge["expectedHeadSha"], "h1")
        self.assertNotIn("merge", types(actions), "the PR merge button (squash-only on main) is never used")

    def test_no_merge_without_two_distinct_approvals_or_green_checks(self):
        one = pr(approvals=["a", "A"], checks={"c": "success"})
        self.assertNotIn("merge", types(monitor_step(one, [], {}, OPENED)))
        red = pr(approvals=["a", "b"], checks={"c": "success", "d": "failure"})
        self.assertNotIn("merge", types(monitor_step(red, [], {}, OPENED)))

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
