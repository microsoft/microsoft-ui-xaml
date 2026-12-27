from datetime import datetime, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.dashboard_live import (  # noqa: E402
    classify_pr,
    current_lkg,
    parse_cut,
    parse_finish,
    parse_plan,
    pool_summary,
    request_states,
    slash_commands,
    staging_status,
    summarize_run,
    trend,
)

NOW = datetime(2026, 12, 22, 5, 0, tzinfo=timezone.utc)


def build(**kw):
    base = {"id": 1, "status": "completed", "result": "failed", "queueTime": "2026-12-21T19:00:00Z",
            "startTime": "2026-12-21T19:00:10Z", "finishTime": "2026-12-22T00:10:00Z", "sourceVersion": "abc"}
    base.update(kw)
    return base


def stages(**results):
    names = {"build": "Build", "bvt": "BVT", "changeTests": "Change-specific tests", "finish": "Finish"}
    return [{"type": "Stage", "name": names[k], "state": "completed", "result": v} for k, v in results.items()]


class PrBoardTests(unittest.TestCase):
    def test_columns(self):
        open_pr = {"state": "OPEN", "isDraft": False, "reviewDecision": None, "unresolvedThreads": 0, "checks": "SUCCESS"}
        self.assertEqual(classify_pr(open_pr, False, False), "waiting-on-review")
        for change in ({"isDraft": True}, {"reviewDecision": "CHANGES_REQUESTED"}, {"unresolvedThreads": 2},
                       {"checks": "FAILURE"}):
            self.assertEqual(classify_pr(dict(open_pr, **change), False, False), "waiting-on-author")
        merged = {"state": "MERGED"}
        self.assertEqual(classify_pr(merged, False, False), "merged-in-staging")
        self.assertEqual(classify_pr(merged, True, False), "in-lkg")
        self.assertEqual(classify_pr(merged, True, True), "promoted")
        self.assertIsNone(classify_pr({"state": "CLOSED"}, False, False))


class LogParsingTests(unittest.TestCase):
    def test_finish_plan_and_cut_lines(self):
        finish = ("2026-12-22T00:10:26.3Z ADO tasks are off; Teams only for INC-202612211855-1\n"
                  "2026-12-22T00:10:26.3Z run 168688920: fail (test); consecutiveFailures=3 stalled=True")
        self.assertEqual(parse_finish(finish), {"incident": "INC-202612211855-1", "result": "fail",
                                                "failureType": "test", "consecutiveFailures": 3, "stalled": True})
        self.assertEqual(parse_finish("run 5: pass; consecutiveFailures=0 stalled=False")["result"], "pass")
        plan = "2026-12-22T00:01Z plan: run=False reason=pipeline stalled; waiting for /staging resume window=0 selectors=0"
        self.assertEqual(parse_plan(plan), {"run": False, "reason": "pipeline stalled; waiting for /staging resume",
                                            "window": 0, "selectors": 0})
        self.assertEqual(parse_cut("promotion cut: False (staging is frozen; promotion waits for a green run)"),
                         {"cut": False, "reason": "staging is frozen; promotion waits for a green run"})
        self.assertFalse(parse_cut('ClientError: 422 {"message":"Reference already exists"}')["cut"])


class RunTests(unittest.TestCase):
    def test_validated_failure_with_classification(self):
        run = summarize_run(build(), stages(build="succeeded", bvt="succeeded", changeTests="failed", finish="failed"),
                            {"result": "fail", "failureType": "test", "incident": "INC-1"})
        self.assertEqual((run["outcome"], run["failureType"], run["infra"], run["incident"]), ("fail", "test", "pass", "INC-1"))
        self.assertEqual(run["stages"], {"build": "pass", "bvt": "pass", "changeTests": "fail", "finish": "fail"})
        infra = summarize_run(build(), stages(build="succeeded"), {"result": "fail", "failureType": "infra"})
        self.assertEqual(infra["infra"], "fail")

    def test_plan_skip_running_and_cancelled(self):
        self.assertEqual(summarize_run(build(result="succeeded"))["outcome"], "skipped")
        self.assertEqual(summarize_run(build(status="inProgress", result=None, finishTime=None))["outcome"], "running")
        self.assertEqual(summarize_run(build(result="canceled"), stages(build="canceled"))["outcome"], "cancelled")

    def test_a_failed_plan_is_a_failed_run_not_a_skip(self):
        run = summarize_run(build(result="failed"), stages(build="skipped", finish="skipped"), {})
        self.assertEqual((run["outcome"], run["failureType"], run["infra"]), ("fail", "plan", "fail"))
        day = trend([run], NOW, days=2)[-1]  # queued 19:00 UTC on 21 Dec = 22 Dec IST
        self.assertEqual((day["infra"], day["last"]), (1, "fail"))

    def test_current_lkg_follows_the_pointer_after_an_invalidation(self):
        tags = [{"tag": "staging-lkg/20261222-0400", "sha": "n" * 40, "createdAt": "2026-12-22T04:00:00Z"},
                {"tag": "staging-lkg/20261218-1117", "sha": "o" * 40, "createdAt": "2026-12-18T06:17:00Z"}]
        self.assertEqual(current_lkg(tags, {"sha": "o" * 40, "createdAt": "x"})["tag"], "staging-lkg/20261218-1117")
        self.assertEqual(current_lkg(tags, None)["tag"], "staging-lkg/20261222-0400")
        self.assertIsNone(current_lkg([], None))

    def test_status_precedence(self):
        failed = summarize_run(build(), stages(build="succeeded"), {"result": "fail", "failureType": "test"})
        passed = summarize_run(build(result="succeeded"), stages(build="succeeded"), {"result": "pass"})
        self.assertEqual(staging_status(False, [dict(failed, stalled=True)], {}), "stalled")
        self.assertEqual(staging_status(True, [failed], {"reason": "pipeline stalled; waiting"}), "stalled")
        self.assertEqual(staging_status(True, [failed], {}), "frozen")
        self.assertEqual(staging_status(False, [failed], {}), "failing")
        self.assertEqual(staging_status(False, [passed], {}), "healthy")

    def test_recorded_state_decides_and_comments_are_only_requests(self):
        stalled = dict(summarize_run(build(), stages(build="succeeded"), {"result": "fail", "failureType": "test"}),
                       stalled=True)
        # A resume comment alone never ends the stall; the recorded state does once the monitor applied it.
        self.assertEqual(staging_status(True, [stalled], {}), "stalled")
        self.assertEqual(staging_status(True, [stalled], {}, {"stalled": False, "frozen": True}), "frozen")
        self.assertEqual(staging_status(False, [stalled], {}, {"stalled": True}), "stalled")
        self.assertEqual(staging_status(False, [stalled], {}, {"killSwitch": True}), "kill-switch")

    def test_requests_take_the_outcome_recorded_on_their_own_comment(self):
        now = datetime(2026, 12, 22, 9, 20, tzinfo=timezone.utc)
        # Two resumes by one person: each row gets only its own comment's outcome, never a neighbour's.
        overrides = [{"id": 1, "at": "2026-12-22T09:00:00Z", "actor": "op", "command": "/staging resume first"},
                     {"id": 2, "at": "2026-12-22T09:01:00Z", "actor": "op", "command": "/staging resume second"},
                     {"id": 3, "at": "2026-12-22T09:10:00Z", "actor": "op", "command": "/staging resume third"},
                     {"id": 4, "at": "2026-12-22T08:00:00Z", "actor": "op", "command": "/staging resume old"},
                     {"id": 5, "at": "2026-12-22T08:30:00Z", "actor": "op", "command": "/staging pause legacy"}]
        outcomes = {"1": {"result": "denied"}, "2": {"result": "ok"}, "5": {"at": "2026-12-22T08:31:00Z"}}
        states = [o["state"] for o in request_states(overrides, outcomes, now)]
        self.assertEqual(states, ["denied", "applied", "pending", "not handled", "unconfirmed"])
        self.assertEqual({o["state"] for o in request_states(overrides, None, now)}, {"unconfirmed"})

    def test_a_queued_command_is_applied_only_when_its_request_is_done(self):
        rows = [{"id": i, "at": "2026-12-22T09:00:00Z", "actor": "op", "command": "/staging rollback bad"}
                for i in range(1, 6)]
        queued = lambda status: {"result": "queued", "requestKey": "k", "request": status and {"status": status}}
        outcomes = {"1": queued("pending"), "2": queued("done"), "3": queued("failed: no open incident to roll back"),
                    "4": queued("skipped: no processor"), "5": queued(None)}
        self.assertEqual([o["state"] for o in request_states(rows, outcomes)],
                         ["queued", "applied", "failed", "skipped", "unconfirmed"])

    def test_a_newer_run_that_planned_to_validate_ends_the_stall(self):
        stalled = dict(summarize_run(build(), stages(build="succeeded"), {"result": "fail", "failureType": "test"}),
                       stalled=True)
        running = summarize_run(build(id=2, status="inProgress", result=None, finishTime=None,
                                      queueTime="2026-12-22T09:02:00Z"))
        self.assertEqual(staging_status(True, [running, stalled], {"run": True, "reason": "forced"}), "frozen")

    def test_trend_buckets_by_ist_day(self):
        runs = [
            summarize_run(build(queueTime="2026-12-21T19:00:00Z"), stages(build="succeeded"),
                          {"result": "fail", "failureType": "infra"}),  # 22 Dec 00:30 IST
            summarize_run(build(queueTime="2026-12-21T10:00:00Z", result="succeeded"), stages(build="succeeded"),
                          {"result": "pass"}),
            summarize_run(build(queueTime="2026-12-21T11:00:00Z", result="succeeded")),
        ]
        days = {d["date"]: d for d in trend(runs, NOW, days=3)}
        self.assertEqual(sorted(days), ["2026-12-20", "2026-12-21", "2026-12-22"])
        self.assertEqual((days["2026-12-22"]["infra"], days["2026-12-22"]["last"]), (1, "fail"))
        self.assertEqual((days["2026-12-21"]["pass"], days["2026-12-21"]["skipped"]), (1, 1))


class GitSourceTests(unittest.TestCase):
    def test_git_failures_are_reported_not_hidden(self):
        import tempfile
        from agentstaging.dashboard_live import LiveCollector

        with tempfile.TemporaryDirectory() as empty:  # not a git repository
            collector = LiveCollector("o/r", "https://ado/o/p", lambda: "", lambda: "", empty)
            with self.assertRaises(RuntimeError):
                collector.ancestry("origin/main")
            warnings = []
            with self.assertRaises(RuntimeError):
                collector.lkg(warnings)
            self.assertTrue(warnings and "git fetch failed" in warnings[0])

    def test_unreadable_tracking_issue_is_reported_without_the_response_body(self):
        from agentstaging.clients import ClientError
        from agentstaging.dashboard_live import LiveCollector

        collector = LiveCollector("o/r", "https://ado/o/p", lambda: "", lambda: "", ".", tracking_issue=7)

        class FailingHttp:
            def request(self, *args, **kwargs):
                raise ClientError(502, "Bad Gateway", "https://api.github.com/x", body="secret-ish body")

        collector._gh = lambda: FailingHttp()
        with self.assertRaises(RuntimeError) as raised:
            collector.tracking_comments()
        self.assertIn("502", str(raised.exception))
        self.assertNotIn("secret-ish", str(raised.exception))


class MiscTests(unittest.TestCase):
    def test_slash_commands_and_pools(self):
        comments = [{"body": "context\n/staging resume pilot\nmore", "created_at": "2026-12-21T08:00:00Z",
                     "user": {"login": "a"}, "html_url": "u"},
                    {"body": "no command", "created_at": "2026-12-22T08:00:00Z", "user": {"login": "b"}}]
        self.assertEqual([c["command"] for c in slash_commands(comments)], ["/staging resume pilot"])
        agents = [{"status": "online", "assignedRequest": {}}, {"status": "online"},
                  {"status": "offline", "assignedRequest": {}}, {"status": "online", "enabled": False}]
        self.assertEqual(pool_summary("p", agents), {"name": "p", "total": 4, "online": 2, "busy": 1, "idle": 1,
                                                     "offline": 2, "utilization": 50})


if __name__ == "__main__":
    unittest.main()
