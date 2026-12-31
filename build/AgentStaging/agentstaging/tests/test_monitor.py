from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.monitor import monitor_step, on_promotion_merged  # noqa: E402
from agentstaging.promotion import MERGE_METHOD_WARNING  # noqa: E402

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
        "unresolvedThreads": 0,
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
        self.assertIn("/promotion amend <reason>", next(a for a in actions if a["type"] == "notify")["body"])
        self.assertIn("/promotion amend <reason>", actions[-1]["summary"])

    def test_amended_promotion_needs_fresh_approvals_and_a_run_after_the_amendment(self):
        amended = {"amendedAt": "2026-12-11T06:00:00Z", "amendments": [{
            "at": "2026-12-11T06:00:00Z", "actor": "owner", "reason": "review fixes", "fromSha": "h1", "toSha": "h2",
            "commits": [{"sha": "c" * 40, "title": "Fix review nit", "author": "dev"}]}]}
        before = [{"login": "a", "submittedAt": "2026-12-11T05:00:00Z"},
                  {"login": "b", "submittedAt": "2026-12-11T06:00:00Z"}]
        after = [{"login": "a", "submittedAt": "2026-12-11T06:10:00Z"},
                 {"login": "b", "submittedAt": "2026-12-11T06:20:00.123Z"}]
        ok = dict(headSha="h2", expectedHeadSha="h2", mergeCommitSha="m2", checks={"WinUI-GitHub-PR": "success"})
        old_run = {"id": 80, "result": "succeeded", "status": "completed", "sourceVersion": "m2", "jobs": [],
                   "finishTime": "2026-12-11T05:59:00.1234567Z"}
        new_run = dict(old_run, id=81, finishTime="2026-12-11T06:30:00.5Z")
        now = OPENED + timedelta(hours=5)

        stale_approvals = monitor_step(pr(approvals=before, **ok), [new_run], amended, now)
        self.assertNotIn("merge", types(stale_approvals))
        self.assertIn("Approvals after amendment 1: 0/2", stale_approvals[-1]["summary"])

        stale_run = monitor_step(pr(approvals=after, **ok), [old_run], amended, now)
        self.assertNotIn("merge", types(stale_run))
        self.assertIn("request-pr-validation", types(stale_run))
        self.assertIn("before amendment 1", stale_run[-1]["summary"])

        merged = monitor_step(pr(approvals=after, **ok), [old_run, new_run], amended, now)
        merge = next(a for a in merged if a["type"] == "merge")
        self.assertEqual((merge["candidate"], merge["expectedHeadSha"]), ("m2", "h2"))
        summary = merged[-1]["summary"]
        self.assertIn("### Amendments", summary)
        self.assertIn("Fix review nit (dev)", summary)
        self.assertIn("@owner: review fixes", summary)

    def test_review_clock_restarts_at_the_amendment(self):
        amended = {"amendedAt": "2026-12-11T20:00:00Z", "amendments": [{"at": "2026-12-11T20:00:00Z"}],
                   "reminded": False}
        quiet = monitor_step(pr(), [], amended, OPENED + timedelta(hours=24))
        self.assertFalse({"escalate", "remind-reviewers"} & set(types(quiet)))
        self.assertIn("remind-reviewers", types(monitor_step(pr(), [], amended, OPENED + timedelta(hours=26))))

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

    def test_unresolved_or_unreadable_review_threads_block_merge(self):
        good = [{"id": 77, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}]
        ready = dict(approvals=["a", "b"], checks={"WinUI-GitHub-PR": "success"})
        self.assertIn("merge", types(monitor_step(pr(**ready), good, {}, OPENED)))
        open_thread = monitor_step(pr(unresolvedThreads=2, **ready), good, {}, OPENED)
        self.assertNotIn("merge", types(open_thread))
        self.assertIn("2 unresolved review thread(s)", open_thread[-1]["summary"])
        unreadable = monitor_step(pr(unresolvedThreads=None, **ready), good, {}, OPENED)
        self.assertNotIn("merge", types(unreadable))
        self.assertIn("Review threads could not be read", unreadable[-1]["summary"])

    def test_required_checks_must_be_present_and_successful(self):
        good = [{"id": 77, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}]
        required = ["license/cla", "WinUI-GitHub-PR (OneBranch)"]
        ready = dict(approvals=["a", "b"], requiredChecks=required)
        missing = monitor_step(pr(checks={"WinUI-GitHub-PR (OneBranch)": "success"}, **ready), good, {}, OPENED)
        self.assertNotIn("merge", types(missing))
        self.assertIn("Required check(s) missing: license/cla.", missing[-1]["summary"])
        failed = monitor_step(pr(checks={"license/cla": "failure", "WinUI-GitHub-PR (OneBranch)": "success"}, **ready),
                              good, {}, OPENED)
        self.assertNotIn("merge", types(failed))
        self.assertIn("Required check(s) not successful: license/cla (failure).", failed[-1]["summary"])
        skipped = monitor_step(pr(checks={"license/cla": "skipped", "WinUI-GitHub-PR (OneBranch)": "success"}, **ready),
                               good, {}, OPENED)
        self.assertNotIn("merge", types(skipped))
        ok = monitor_step(pr(checks={"license/cla": "success", "WinUI-GitHub-PR (OneBranch)": "success"}, **ready),
                          good, {}, OPENED)
        self.assertIn("merge", types(ok))

    def test_draft_promotion_is_never_merged(self):
        good = [{"id": 77, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}]
        actions = monitor_step(pr(approvals=["a", "b"], checks={"c": "success"}, draft=True), good, {}, OPENED)
        self.assertNotIn("merge", types(actions))
        self.assertIn("draft", actions[-1]["summary"])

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

    def test_approvals_from_authors_of_promoted_prs_do_not_count(self):
        good = [{"id": 77, "result": "succeeded", "status": "completed", "sourceVersion": "m1", "jobs": []}]
        authored = pr(approvals=["a", {"login": "Dev-B", "submittedAt": "2026-12-15T04:00:00Z"}],
                      checks={"c": "success"}, batchAuthors=["dev-b"])
        actions = monitor_step(authored, good, {}, OPENED)
        self.assertNotIn("merge", types(actions))
        summary = next(a["summary"] for a in actions if a["type"] == "update-status-comment")
        self.assertIn("Approvals 1/2.", summary)
        self.assertIn("Not counted (authors of promoted PRs): @Dev-B.", summary)
        self.assertIn("merge", types(monitor_step(pr(approvals=["a", "dev-b", "c"], checks={"c": "success"},
                                                     batchAuthors=["dev-b"]), good, {}, OPENED)))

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

    def test_status_comment_starts_with_the_merge_method_warning(self):
        for actions in (monitor_step(pr(), [], {}, OPENED), monitor_step(pr(headSha="x"), [], {}, OPENED)):
            summary = actions[-1]["summary"]
            self.assertTrue(summary.startswith(MERGE_METHOD_WARNING), summary)
        for text in ('"Create a merge commit"', "merges it automatically once", "Never squash or rebase"):
            self.assertIn(text, MERGE_METHOD_WARNING)


class MergedPromotionTests(unittest.TestCase):
    def test_merge_commit_with_two_parents_is_recorded_without_alert(self):
        fields, actions = on_promotion_merged(9, "m9", [{"sha": "main"}, {"sha": "lkg"}])
        self.assertEqual(fields, {"mergedAs": "merge", "mergeCommitSha": "m9"})
        self.assertEqual(actions, [])

    def test_single_parent_merge_is_recorded_as_squash_and_alerts_owners(self):
        fields, actions = on_promotion_merged(9, "m9", [{"sha": "main"}])
        self.assertEqual(fields, {"mergedAs": "squash", "mergeCommitSha": "m9"})
        alert, = actions
        self.assertEqual((alert["type"], alert["recipients"], alert["severity"], alert["reason"], alert["pr"]),
                         ("notify", ["pipeline-owner"], "high", "promotion-squash-merged", 9))
        for text in ("merge main into staging taking main's staging-infrastructure files",
                     "Reconnect staging after a squash-merged promotion", "fast-forward"):
            self.assertIn(text, alert["body"])

    def test_unreadable_merge_commit_alerts_owners_to_check(self):
        for parents in (None, []):
            fields, actions = on_promotion_merged(9, "m9", parents)
            self.assertEqual(fields["mergedAs"], "unknown")
            self.assertEqual((actions[0]["severity"], actions[0]["reason"]), ("high", "promotion-merge-unverified"))
            self.assertIn("Reconnect staging after a squash-merged promotion", actions[0]["body"])


if __name__ == "__main__":
    unittest.main()
