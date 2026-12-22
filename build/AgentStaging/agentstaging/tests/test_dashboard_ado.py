from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import dashboard_ado  # noqa: E402
from datetime import datetime, timezone  # noqa: E402

from agentstaging.dashboard_ado import (  # noqa: E402
    MARKDOWN, PREFIX, actions, incidents, next_times, plan_widgets, planned, render_sections)

CRONS = {"validation": ["0 4,10,16,22 * * *"], "sync": ["30 21 * * *"], "promotion": ["30 2 * * 1-5"]}
LINKS = {"trackingIssue": "https://issue/1", "github": "https://gh/r", "prSearch": "https://gh/r/pulls?q=x"}


def run(run_id, queued, outcome, failure_type="", incident="", stalled=False):
    stage = "pass" if outcome == "pass" else "fail"
    return {"id": run_id, "url": f"https://runs/{run_id}", "sha": "a" * 40, "queuedAt": queued, "finishedAt": queued,
            "minutes": 305, "status": "completed", "outcome": outcome, "failureType": failure_type,
            "incident": incident, "stages": {"build": "pass", "bvt": "pass", "changeTests": stage, "finish": stage},
            "infra": "fail" if failure_type == "infra" else "pass", "stalled": stalled, "consecutiveFailures": 3}


def snapshot():
    pr = {"number": 7, "title": "Fix | pipes <b>", "url": "https://pr/7", "state": "OPEN", "isDraft": False,
          "createdAt": "2026-12-21T00:00:00Z", "updatedAt": "2026-12-21T00:00:00Z", "mergedAt": None,
          "reviewDecision": None, "author": "dev", "labels": ["revert"], "mergeCommit": "", "unresolvedThreads": 1,
          "checks": "SUCCESS"}
    return {
        "generatedAt": "2026-12-22T05:00:00Z", "status": "stalled", "frozen": True,
        "plan": {"reason": "pipeline stalled; waiting for /staging resume"},
        "lkg": {"head": "b" * 40, "latest": {"tag": "staging-lkg/20261218-1117", "sha": "c" * 40,
                                             "createdAt": "2026-12-18T06:18:16Z", "commitsSince": 19},
                "history": [{"tag": "staging-lkg/20261218-1117", "sha": "c" * 40, "createdAt": "2026-12-18T06:18:16Z"}]},
        "runs": [run(3, "2026-12-21T19:00:00Z", "fail", "test", "INC-202612211855-1", stalled=True),
                 run(2, "2026-12-21T13:00:00Z", "fail", "infra", "INC-202612211337-1"),
                 run(1, "2026-12-18T05:00:00Z", "pass")],
        "skippedRuns": 79,
        "trend": [{"date": "2026-12-21", "pass": 0, "test": 1, "build": 0, "infra": 1, "cancelled": 0, "skipped": 4,
                   "last": "fail"}],
        "prBoard": {"waiting-on-review": [], "waiting-on-author": [pr], "merged-in-staging": [], "in-lkg": [],
                    "promoted": []},
        "reverts": [pr], "promotions": [],
        "promotionCuts": [{"id": 9, "url": "https://runs/9", "queuedAt": "2026-12-22T02:30:00Z", "status": "completed",
                           "result": "failed", "cut": True, "reason": "daily promotion from staging-lkg/20261218-1117"}],
        "recovery": [{"pipeline": "probe", "id": 5, "queuedAt": "2026-12-21T19:30:00Z", "status": "completed",
                      "result": "failed", "incident": "INC-202612211855-1", "sha": "d" * 40, "url": "https://runs/5"}],
        "overrides": [{"at": "2026-12-21T08:00:00Z", "actor": "op", "command": "/staging resume pilot", "url": "u"}],
        "pools": [{"name": "WinDevPool-Test", "total": 400, "online": 70, "busy": 70, "idle": 0, "offline": 330,
                   "utilization": 100, "hosted": False, "stagingJobs": {"running": 0, "waiting": 2}}],
        "errors": [],
    }


class RenderTests(unittest.TestCase):
    def test_sections_reflect_the_live_state(self):
        s = render_sections(snapshot(), LINKS, CRONS)
        self.assertEqual(set(s), {name for name, *_ in dashboard_ado.LAYOUT})
        self.assertIn("# WinUI agentic signoff staging pipeline", s["status"])
        self.assertLessEqual(len(dashboard_ado.DASHBOARD_NAME), 32)
        self.assertIn("## 🔴 Staging is STALLED: validation is paused after 3 consecutive failures", s["status"])
        self.assertIn("**Intake** frozen", s["status"])
        self.assertIn("Sign off revert PR [#7](https://pr/7)", s["status"])
        self.assertIn("🔴 **Change tests**", s["pipeline"])
        self.assertIn("⬆ revert lands", s["pipeline"])
        self.assertIn("[`cccccccc`](https://gh/r/commit/" + "c" * 40 + ")", s["trend"])
        self.assertIn("author%3Adev", s["prs"])
        self.assertIn("Waiting on author (1)", s["prs"])
        self.assertIn("1 threads", s["prs"])
        self.assertIn("🟣 fail (infra)", s["runs"])
        self.assertIn("79 scheduled runs", s["runs"])
        self.assertIn("🔴 cut failed", s["promotion"])
        self.assertIn("`/approve-revert INC-202612211855-1 <reason>`", s["overrides"])
        self.assertIn("2 waiting", s["pools"])

    def test_titles_cannot_break_tables_or_inject_html(self):
        prs = render_sections(snapshot(), {})["prs"]
        self.assertIn("Fix \\| pipes \\<b\\>", prs)
        self.assertNotIn("<b>", prs)

    def test_incident_states(self):
        found = {i["id"]: i["state"] for i in incidents(snapshot())}
        self.assertEqual(found, {"INC-202612211855-1": "open", "INC-202612211337-1": "superseded"})

    def test_recorded_state_and_pending_requests_are_shown(self):
        snap = dict(snapshot(), recorded={"stalled": False, "frozen": True, "lastValidatedSha": "b" * 40},
                    overrides=[{"at": "2026-12-22T04:50:00Z", "actor": "op", "command": "/staging resume x",
                                "url": "u", "state": "pending"}])
        s = render_sections(snap, LINKS, CRONS)
        self.assertIn("**State** recorded", s["status"])
        self.assertIn("**pending**", s["status"])
        self.assertIn("| pending |", s["overrides"])
        self.assertIn("**State** inferred from runs", render_sections(snapshot(), LINKS, CRONS)["status"])
        unread = render_sections(dict(snapshot(), overrides=[], overridesUnavailable=True), LINKS, CRONS)
        self.assertIn("unavailable", unread["overrides"])
        self.assertIn("| none |", render_sections(dict(snapshot(), overrides=[]), LINKS, CRONS)["overrides"])

    def test_unreadable_frozen_flag_is_unknown_not_open(self):
        s = render_sections(dict(snapshot(), frozen=None), {})
        self.assertIn("**Intake** unknown", s["status"])
        self.assertIn("frozen flag could not be read", s["status"])
        self.assertIn("state unknown", s["pipeline"])


class PublishCommandTests(unittest.TestCase):
    def test_publishes_without_the_validation_link_when_the_definition_lookup_fails(self):
        import io
        import os
        from contextlib import redirect_stdout
        from unittest import mock
        from agentstaging import cli

        class Collector:
            def __init__(self, *args, **kwargs):
                pass

            def collect(self):
                return dict(snapshot(), errors=["validation runs: 503"])

            def definition(self, key):
                raise RuntimeError("503")

        out = io.StringIO()
        env = {"GITHUB_TOKEN": "t", "ADO_TOKEN": "t", "GATEKEEPER_TOKEN": "", "SYSTEM_ACCESSTOKEN": ""}
        with mock.patch.dict(os.environ, env), mock.patch("agentstaging.dashboard_live.LiveCollector", Collector), \
                redirect_stdout(out):
            code = cli.main(["--dry-run", "dashboard-publish", "--dashboard-id", "d", "--ado-url", "https://ado/p"])
        self.assertEqual(code, 0)
        self.assertIn("dashboard source: validation runs: 503", out.getvalue())
        self.assertIn("run the Validation pipeline", out.getvalue())
        self.assertNotIn("definitionId=", out.getvalue())


class WidgetPlanTests(unittest.TestCase):
    def test_updates_managed_widgets_in_place_and_drops_everything_else(self):
        existing = [
            {"id": "m1", "eTag": "4", "name": PREFIX + "status", "contributionId": MARKDOWN, "settings": "old"},
            {"id": "c1", "name": "WinUI-Staging-Validation", "contributionId": "BuildChartWidget", "settings": "{}"},
            {"id": "o1", "name": "Overview", "contributionId": MARKDOWN, "settings": "stale"},
        ]
        sections = {name: f"text {name}" for name, *_ in dashboard_ado.LAYOUT}
        widgets = {w["name"]: w for w in plan_widgets(existing, sections)}
        self.assertEqual(set(widgets), {PREFIX + name for name, *_ in dashboard_ado.LAYOUT})
        self.assertEqual((widgets[PREFIX + "status"]["id"], widgets[PREFIX + "status"]["eTag"],
                          widgets[PREFIX + "status"]["settings"]), ("m1", "4", "text status"))
        self.assertNotIn("id", widgets[PREFIX + "pipeline"])


class LayoutTests(unittest.TestCase):
    def test_widgets_grow_with_their_content_and_bands_share_a_height(self):
        short = "### Title\n| a | b |\n|---|---|\n| 1 | 2 |"
        long = "### Title\n| a | b |\n|---|---|\n" + "\n".join(f"| row {i} | value |" for i in range(40))
        self.assertGreater(dashboard_ado.estimate_height(long, 5), 3 * dashboard_ado.estimate_height(short, 5))
        narrow = "word " * 200
        self.assertGreater(dashboard_ado.estimate_height(narrow, 4), dashboard_ado.estimate_height(narrow, 10))
        sections = {name: short for name, *_ in dashboard_ado.LAYOUT}
        sections["notifications"] = long
        placed = {name: (column, row, cols, rows) for name, column, row, cols, rows in dashboard_ado.layout(sections)}
        self.assertEqual(placed["incidents"][3], placed["notifications"][3])  # same band, same height
        self.assertGreater(placed["notifications"][3], placed["status"][3])
        # Bands stack without gaps or overlaps.
        self.assertEqual(placed["overrides"][1], placed["incidents"][1] + placed["incidents"][3])


class ScheduleTests(unittest.TestCase):
    NOW = datetime(2026, 12, 22, 7, 30, tzinfo=timezone.utc)  # Tue 13:00 IST

    def test_next_times_for_lists_and_weekdays(self):
        times = next_times("0 4,10,16,22 * * *", self.NOW, 3)
        self.assertEqual([t.strftime("%d %H:%M") for t in times], ["22 10:00", "22 16:00", "22 22:00"])
        friday = datetime(2026, 12, 25, 3, 0, tzinfo=timezone.utc)
        self.assertEqual([t.strftime("%a %d") for t in next_times("30 2 * * 1-5", friday, 2)], ["Mon 28", "Tue 29"])

    def test_planned_runs_say_what_each_run_will_do(self):
        rows = planned(snapshot(), CRONS, self.NOW, LINKS)
        by_pipeline = {}
        for at, what, expect in rows:
            by_pipeline.setdefault(what, expect)
        self.assertIn("stalled", by_pipeline["Staging validation (build + BVT)"])
        self.assertIn("frozen", by_pipeline["Sync from main"])
        self.assertIn("frozen", by_pipeline["Promotion to main (cut)"])
        green = dict(snapshot(), status="healthy", frozen=False, promotionCuts=[])
        rows = {what: expect for at, what, expect in reversed(planned(green, CRONS, self.NOW, LINKS))}
        self.assertIn("validates head", rows["Staging validation (build + BVT)"])
        self.assertIn("opens a promotion PR from staging-lkg/20261218-1117", rows["Promotion to main (cut)"])

    def test_a_plan_failure_on_the_head_is_not_predicted_as_already_validated(self):
        snap = dict(snapshot(), status="failing", frozen=False)
        head = snap["lkg"]["head"]
        plan_failed = dict(snap["runs"][0], sha=head, failureType="plan",
                           stages={"build": "skipped", "bvt": "skipped", "changeTests": "skipped", "finish": "skipped"})
        snap["runs"] = [plan_failed] + snap["runs"][1:]
        expect = next(e for at, what, e in planned(snap, CRONS, self.NOW, LINKS) if what.startswith("Staging"))
        self.assertIn("validates head", expect)
        snap["runs"][1] = dict(snap["runs"][1], sha=head)  # a recorded run on the head: the planner skips it
        expect = next(e for at, what, e in planned(snap, CRONS, self.NOW, LINKS) if what.startswith("Staging"))
        self.assertIn("already validated", expect)

    def test_forecast_follows_the_planners_precedence(self):
        # Kill switch beats the stall and an unvalidated head; a promotion pause beats an LKG ready to cut.
        snap = dict(snapshot(), status="stalled", frozen=False, promotionCuts=[],
                    recorded={"killSwitch": True, "stalled": True, "promotionPaused": True, "lastValidatedSha": ""})
        rows = {what: expect for at, what, expect in reversed(planned(snap, CRONS, self.NOW, LINKS))}
        self.assertIn("kill switch is on", rows["Staging validation (build + BVT)"])
        self.assertIn("promotion paused", rows["Promotion to main (cut)"])

    def test_no_action_when_green(self):
        green = dict(snapshot(), status="healthy", frozen=False, reverts=[],
                     prBoard={k: [] for k in ("waiting-on-review", "waiting-on-author", "merged-in-staging", "in-lkg",
                                              "promoted")},
                     runs=[dict(snapshot()["runs"][2])])
        self.assertEqual(actions(green, LINKS), [])
        self.assertIn("No action needed", render_sections(green, LINKS, CRONS)["status"])


if __name__ == "__main__":
    unittest.main()
