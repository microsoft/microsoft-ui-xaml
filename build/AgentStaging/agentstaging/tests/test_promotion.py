from datetime import datetime, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.models import LkgRecord, PipelineState, StagingCommit  # noqa: E402
from agentstaging.promotion import (  # noqa: E402
    build_manifest,
    classify_promotion_failure,
    ejected_in_window,
    on_promotion_failure,
    promoted_commits,
    render_pr_body,
    revert_targets,
    reverted_in_window,
    should_cut,
    working_days_since,
)

OWNERS = {"schedules": {"promotionIst": "08:00"}}
LKG = LkgRecord(sha="abc123", tag="staging-lkg/20261211-0100", runId="r1", createdAt="2026-12-11T01:00:00Z")


def utc(text):
    return datetime.strptime(text, "%Y-%m-%dT%H:%M").replace(tzinfo=timezone.utc)


class ShouldCutTests(unittest.TestCase):
    def test_cuts_at_or_after_0800_ist(self):
        # 08:00 IST == 02:30 UTC.
        self.assertFalse(should_cut(PipelineState(), LKG, None, utc("2026-12-11T02:29"), OWNERS)[0])
        self.assertTrue(should_cut(PipelineState(), LKG, None, utc("2026-12-11T02:30"), OWNERS)[0])

    def test_ist_day_boundary(self):
        # 19:00 UTC on Dec 10 is 00:30 IST on Dec 11: new IST day but before 08:00.
        last = utc("2026-12-10T02:30")
        ok, reason = should_cut(PipelineState(), LKG, None, utc("2026-12-10T19:00"), OWNERS, last_cut_at=last)
        self.assertFalse(ok)
        self.assertIn("08:00", reason)
        # 18:29 UTC on Dec 10 is 23:59 IST on Dec 10: same IST day as the last cut.
        ok, reason = should_cut(PipelineState(), LKG, None, utc("2026-12-10T18:29"), OWNERS, last_cut_at=last)
        self.assertFalse(ok)
        self.assertIn("already", reason)
        self.assertTrue(should_cut(PipelineState(), LKG, None, utc("2026-12-11T02:30"), OWNERS, last_cut_at=last)[0])

    def test_skips(self):
        now = utc("2026-12-11T03:00")
        self.assertFalse(should_cut(PipelineState(promotionPaused=True), LKG, None, now, OWNERS)[0])
        ok, reason = should_cut(PipelineState(), LKG, {"number": 7}, now, OWNERS)
        self.assertFalse(ok)
        self.assertIn("open", reason)
        self.assertFalse(should_cut(PipelineState(), None, None, now, OWNERS)[0])
        self.assertFalse(should_cut(PipelineState(), LKG, None, now, OWNERS, last_promoted_sha="abc123")[0])
        unpromotable = LkgRecord(sha="d", tag="t", runId="r", createdAt="", promotable=False)
        self.assertFalse(should_cut(PipelineState(), unpromotable, None, now, OWNERS)[0])

    def test_same_day_recut_bypasses_daily_limit(self):
        now = utc("2026-12-11T06:00")
        ok, _ = should_cut(PipelineState(), LKG, None, now, OWNERS, last_cut_at=utc("2026-12-11T02:30"), recut=True)
        self.assertTrue(ok)

    def test_skips_while_frozen_on_weekends_and_for_an_lkg_already_cut(self):
        friday = utc("2026-12-11T03:00")
        ok, reason = should_cut(PipelineState(frozen=True), LKG, None, friday, OWNERS)
        self.assertEqual((ok, "frozen" in reason), (False, True))
        ok, reason = should_cut(PipelineState(), LKG, None, utc("2026-12-12T03:00"), OWNERS)
        self.assertEqual((ok, "weekend" in reason), (False, True))
        # A closed (stale) promotion already used this LKG: re-cutting it fails on the existing branch.
        ok, reason = should_cut(PipelineState(), LKG, None, friday, OWNERS, cut_shas={"abc123"})
        self.assertEqual((ok, "already cut" in reason), (False, True))
        self.assertTrue(should_cut(PipelineState(), LKG, None, friday, OWNERS, cut_shas={"abc123"}, recut=True)[0])

    def test_kill_switch_stops_every_cut_including_a_recut(self):
        ok, reason = should_cut(PipelineState(killSwitch=True, killSwitchReason="incident"), LKG, None,
                                utc("2026-12-11T03:00"), OWNERS, recut=True)
        self.assertEqual((ok, reason), (False, "kill switch on: incident"))

    def test_ejected_pr_blocks_until_reverted_in_the_window(self):
        def c(pr, title, kind="agent"):
            return StagingCommit(sha=f"s{pr}", pr=pr, title=title, kind=kind)

        window = [c(10, "Fix (#10)"), c(12, "Other (#12)")]
        self.assertEqual(ejected_in_window(window, {10, 99}), [10])
        self.assertEqual(ejected_in_window(window + [c(20, "Revert #100, #10 (staging-break) (#20)", "revert")],
                                           {10}), [])
        self.assertEqual(ejected_in_window(window + [c(21, 'Revert "Other (#12)" (#21)', "revert")], {10}), [10])
        self.assertEqual(ejected_in_window(window + [c(22, "Revert #101 (staging-break) (#22)", "revert")], {10}), [10])

    def test_promoted_commits_drop_syncs_reverted_pairs_and_ejected_prs(self):
        def c(pr, title, kind="agent"):
            return StagingCommit(sha=f"s{pr}", pr=pr, title=title, kind=kind)

        window = [c(10, "Fix (#10)"), c(0, "Merge main into staging", "sync"), c(11, "Other (#11)"),
                  c(12, "Ejected (#12)"), c(13, "Kept (#13)"),
                  c(20, "Revert #10, #12 (staging-break) (#20)", "revert"),
                  # Reverts a PR promoted earlier: it changes main, so it is promoted.
                  c(21, 'Revert "Old (#5)" (#21)', "revert"),
                  # Names an in-window PR and one already on main: kept, only #11 is dropped.
                  c(22, "Revert #11, #6 (staging-break) (#22)", "revert")]
        self.assertEqual(reverted_in_window(window), [10, 11, 12])
        self.assertEqual([x.pr for x in promoted_commits(window, {12, 13})], [21, 22])
        self.assertEqual([x.pr for x in promoted_commits(window)], [13, 21, 22])

    def test_a_reverted_revert_restores_its_target(self):
        def c(pr, title, kind="agent"):
            return StagingCommit(sha=f"s{pr}", pr=pr, title=title, kind=kind)

        restored = [c(10, "Fix (#10)"), c(12, 'Revert "Fix (#10)" (#12)', "revert"),
                    c(15, 'Revert "Revert "Fix (#10)" (#12)" (#15)', "revert")]
        # #12 and #15 cancel out; #10's change is promoted and listed as #10.
        self.assertEqual([x.pr for x in promoted_commits(restored)], [10])
        self.assertEqual(reverted_in_window(restored), [12])
        self.assertEqual(ejected_in_window(restored, {10}), [10])
        # Reverting it a third time removes everything again.
        again = restored + [c(18, 'Revert "Revert "Revert "Fix (#10)" (#12)" (#15)" (#18)', "revert")]
        self.assertEqual(promoted_commits(again), [])
        self.assertEqual(ejected_in_window(again, {10}), [])

    def test_a_revert_targets_only_what_it_names_not_every_mentioned_pr(self):
        def c(pr, title, kind="agent", sha=None, reverts=()):
            return StagingCommit(sha=f"s{pr}" if sha is None else sha, pr=pr, title=title, kind=kind,
                                 reverts=list(reverts))

        self.assertEqual(revert_targets('Revert "Follow up #10 (#11)" (#12)'), {11})
        self.assertEqual(revert_targets("Revert #10, #11 (staging-break) (#20)"), {10, 11})
        self.assertEqual(revert_targets("Revert staging incident INC-1 (#30)"), set())
        # #10 is only mentioned by #11's title; reverting #11 must not drop #10 from the manifest.
        window = [c(10, "Fix (#10)"), c(11, "Follow up #10 (#11)"),
                  c(12, 'Revert "Follow up #10 (#11)" (#12)', "revert")]
        self.assertEqual(reverted_in_window(window), [11])
        self.assertEqual([x.pr for x in promoted_commits(window)], [10])
        self.assertEqual(ejected_in_window(window, {10}), [10])
        # A revert found by sha ("This reverts commit ..."), with no target in its title.
        window = [c(10, "Fix (#10)", sha="abc1234def"), c(30, "Revert staging incident INC-1 (#30)", "revert",
                                                            reverts=["abc1234"])]
        self.assertEqual(reverted_in_window(window), [10])
        self.assertEqual([x.pr for x in promoted_commits(window)], [])
        # It also reverts a commit outside the window, so it changes main and is promoted.
        window[1] = c(30, "Revert staging incident INC-1 (#30)", "revert", reverts=["abc1234", "fff9999"])
        self.assertEqual([x.pr for x in promoted_commits(window)], [30])
        # A commit without a sha never matches a sha-based revert.
        self.assertEqual(reverted_in_window([c(10, "Fix (#10)", sha=""), window[1]]), [])


class StaleTests(unittest.TestCase):
    def test_working_days_skip_weekends(self):
        # Thu 10 Dec -> Mon 14 Dec IST: Fri and Mon are 2 working days.
        self.assertEqual(working_days_since(utc("2026-12-10T05:00"), utc("2026-12-14T05:00")), 2)
        self.assertEqual(working_days_since(utc("2026-12-10T05:00"), utc("2026-12-15T05:00")), 3)
        self.assertEqual(working_days_since(None, utc("2026-12-15T05:00")), 0)


class ManifestTests(unittest.TestCase):
    def setUp(self):
        self.commits = [
            StagingCommit(sha="c1", pr=11, title="Fix A", author="alice", agent="copilot", model="m1", tests=["T1"]),
            StagingCommit(sha="c2", pr=12, title="Sync", kind="sync"),
            StagingCommit(sha="c3", pr=13, title="Fix B", author="bob", owner="carol", agent="cortex", model="m2"),
        ]

    def test_manifest(self):
        reverts = [{"revertedSha": "c1", "relanded": False}, {"revertedSha": "c3", "relanded": True}]
        m = build_manifest(LKG, self.commits, reverts, now=utc("2026-12-11T02:30"))
        self.assertEqual(m["branch"], "promote/20261211-0230")
        self.assertEqual((m["lkgSha"], m["lkgTag"]), ("abc123", LKG.tag))
        self.assertEqual([p["pr"] for p in m["prs"]], [11, 13])
        self.assertEqual(m["prs"][0]["owner"], "alice")
        self.assertEqual(m["prs"][1]["owner"], "carol")
        self.assertEqual(m["revertedOnMain"], [11])
        self.assertEqual(m["title"], "[Agent batch] 2026-12-11: 2 PRs")

    def test_title_names_the_areas_by_pr_count(self):
        area_owners = {"areas": [
            {"id": "P5", "name": "XAML Compiler", "paths": ["src/XamlCompiler/**"]},
            {"id": "C1", "name": "Lists & Repeater", "paths": ["controls/dev/Repeater/**"]},
            {"id": "C9", "name": "TreeView", "paths": ["controls/dev/TreeView/**"]}]}
        commits = [StagingCommit(sha="1", pr=1, title="One (#1)", files=["src/XamlCompiler/a.cs"]),
                   StagingCommit(sha="2", pr=2, title="Two (#2)", files=["src/XamlCompiler/b.cs"]),
                   StagingCommit(sha="3", pr=3, title="Three (#3)", files=["controls/dev/TreeView/c.cpp"]),
                   StagingCommit(sha="4", pr=4, title="Four (#4)", files=["docs/readme.md"]),
                   StagingCommit(sha="5", pr=5, title='Revert "Two (#2)" (#5)', kind="revert",
                                 files=["src/XamlCompiler/b.cs"])]
        m = build_manifest(LKG, commits, [], now=utc("2026-12-11T02:30"), area_owners=area_owners)
        self.assertEqual(m["title"], "[Agent batch] 2026-12-11: XAML Compiler (2), TreeView (1), Other (1) - 4 PRs, 1 revert")
        self.assertEqual(m["areaNames"], {"P5": "XAML Compiler", "C9": "TreeView"})
        self.assertIn("| #1 | One (#1) |  |  |  | XAML Compiler |", render_pr_body(m))

        wide = {"areas": [{"id": f"A{i}", "name": f"Area number {i} with a long name", "paths": [f"a{i}/**"]}
                          for i in range(6)]}
        many = [StagingCommit(sha=str(i), pr=i, title=f"T{i}", files=[f"a{i}/x"]) for i in range(6)]
        title = build_manifest(LKG, many, [], now=utc("2026-12-11T02:30"), area_owners=wide)["title"]
        self.assertLessEqual(len(title), 120)
        self.assertRegex(title, r"^\[Agent batch\] 2026-12-11: Area number 0 with a long name \(1\), .* \+\d more areas - 6 PRs$")

    def test_single_pr_batch_uses_the_pr_title(self):
        m = build_manifest(LKG, [StagingCommit(sha="1", pr=7, title="TreeView: raise DragOver (#7)")], [],
                           now=utc("2026-12-11T02:30"))
        self.assertEqual(m["title"], "[Agent batch] 2026-12-11: TreeView: raise DragOver (#7)")

    def test_authors_are_listed_and_named_owner_when_there_is_no_trailer(self):
        m = build_manifest(LKG, self.commits, [], now=utc("2026-12-11T02:30"), authors={11: ["dev-a"], 13: ["carol", "dev-b"]})
        self.assertEqual([p["owner"] for p in m["prs"]], ["dev-a", "carol"])
        self.assertEqual(m["authors"], ["carol", "dev-a", "dev-b"])
        self.assertIn("their approvals do not count toward the 2 required approvals", render_pr_body(m))

    def test_render_body(self):
        body = render_pr_body(build_manifest(LKG, self.commits, [], now=utc("2026-12-11T02:30")))
        self.assertIn("| #11 | Fix A | alice | copilot | m1 |", body)
        self.assertIn("abc123", body)

    def test_body_starts_with_the_merge_method_warning(self):
        body = render_pr_body(build_manifest(LKG, self.commits, [], now=utc("2026-12-11T02:30")))
        warning = body[:body.index("| PR |")]
        for text in ('"Create a merge commit"', "merges it automatically once", "Never squash or rebase",
                     "every sync from main conflicts"):
            self.assertIn(text, warning)


class ClassifyTests(unittest.TestCase):
    def test_infra_only(self):
        jobs = [{"name": "x", "result": "failed", "failedTests": [], "infra": True}]
        self.assertEqual(classify_promotion_failure(jobs, {"failingTests": set(), "green": True}), "infra")

    def test_pre_existing(self):
        jobs = [{"name": "t", "result": "failed", "failedTests": ["A", "B"]}]
        status = {"failingTests": {"A", "B", "C"}, "green": False}
        self.assertEqual(classify_promotion_failure(jobs, status), "pre-existing-on-main")

    def test_batch_caused_when_new_test_fails(self):
        jobs = [
            {"name": "t", "result": "failed", "failedTests": ["A", "NEW"]},
            {"name": "i", "result": "failed", "infra": True},
        ]
        self.assertEqual(classify_promotion_failure(jobs, {"failingTests": {"A"}, "green": False}), "batch-caused")

    def test_flaky_beyond_pipeline_rule(self):
        jobs = [{"name": "t", "result": "failed", "failedTests": ["X"], "flaky": True}]
        self.assertEqual(classify_promotion_failure(jobs, {"failingTests": set(), "green": True}), "flaky")

    def test_build_failure_on_green_main_is_batch(self):
        jobs = [{"name": "build x86chk", "result": "failed", "failedTests": []}]
        self.assertEqual(classify_promotion_failure(jobs, {"failingTests": set(), "green": True}), "batch-caused")


class OnFailureTests(unittest.TestCase):
    NOW = utc("2026-12-11T05:00")

    def types(self, actions):
        return [a["type"] for a in actions]

    def test_infra_reruns_after_one_hour_once(self):
        rec, actions = on_promotion_failure({"pr": 5, "attempts": 0}, "infra", self.NOW)
        rerun = [a for a in actions if a["type"] == "rerun-failed-jobs"]
        self.assertEqual(rerun[0]["notBefore"], "2026-12-11T06:00:00Z")
        self.assertIn("notify", self.types(actions))
        self.assertIn("create-or-update-ado-task", self.types(actions))
        rec, actions = on_promotion_failure(rec, "infra", self.NOW)
        self.assertNotIn("rerun-failed-jobs", self.types(actions))

    def test_pre_existing_labels_and_waits(self):
        rec, actions = on_promotion_failure({"pr": 5}, "pre-existing-on-main", self.NOW)
        self.assertIn({"type": "add-label", "pr": 5, "label": "blocked-by-main"}, actions)
        self.assertEqual(rec["state"], "blocked-by-main")

    def test_batch_caused(self):
        rec, actions = on_promotion_failure({"pr": 5, "lkgSha": "abc"}, "batch-caused", self.NOW)
        t = self.types(actions)
        for expected in ("culprit-search", "close-pr", "mark-lkgs-not-promotable", "recut-promotion", "notify"):
            self.assertIn(expected, t)
        task = next(a for a in actions if a["type"] == "create-or-update-ado-task")
        self.assertEqual(task["tags"], ["promotion-break", "batch"])
        self.assertEqual(task["key"], "promotion-pr-5")
        self.assertTrue(next(a for a in actions if a["type"] == "recut-promotion")["sameDay"])

    def test_third_attempt_pauses(self):
        rec, actions = on_promotion_failure({"pr": 5, "attempts": 2}, "batch-caused", self.NOW)
        self.assertEqual(rec["attempts"], 3)
        self.assertEqual(rec["state"], "paused")
        t = self.types(actions)
        self.assertIn("pause-promotion", t)
        self.assertNotIn("recut-promotion", t)
        self.assertNotIn("rerun-failed-jobs", t)
        self.assertIn("notify", t)
        task = next(a for a in actions if a["type"] == "create-or-update-ado-task")
        self.assertIn("paused", task["tags"])

    def test_record_is_not_mutated(self):
        original = {"pr": 5, "attempts": 0}
        on_promotion_failure(original, "infra", self.NOW)
        self.assertEqual(original, {"pr": 5, "attempts": 0})


if __name__ == "__main__":
    unittest.main()
