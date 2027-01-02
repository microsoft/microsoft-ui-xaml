from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.culprit import (DIFFERENT, FAIL, NOT_RUN, PASS, aggregate, classify_probe, confirm,  # noqa: E402
                                  next_bisect, pre_existing, probe_plan, probe_selectors)
from agentstaging.models import StagingCommit  # noqa: E402


def window(n, sync=()):
    return [StagingCommit(sha=f"s{i}", pr=100 + i, kind="sync" if i in sync else "agent") for i in range(n)]


class ProbePlanTests(unittest.TestCase):
    def test_ranked_first_then_remaining_skipping_sync_and_outsiders(self):
        w = window(5, sync={2})
        self.assertEqual(probe_plan(w, [103, 999, 102, 103]), [103, 100, 101, 104])

    def test_accepts_dict_commits(self):
        w = [c.to_dict() for c in window(2)]
        self.assertEqual(probe_plan(w, [101]), [101, 100])


class NextBisectTests(unittest.TestCase):
    def test_head_counts_as_failing_so_the_search_starts_in_the_window(self):
        self.assertEqual(next_bisect(window(4), {}), "s1")

    def test_binary_search_converges_on_first_failure(self):
        w = window(8)
        culprit = 5
        results = {}
        steps = 0
        while True:
            sha = next_bisect(w, results)
            if sha is None:
                break
            steps += 1
            results[sha] = "fail" if int(sha[1:]) >= culprit else "pass"
        self.assertLessEqual(steps, 4)
        self.assertEqual(confirm(results, w)["culprits"], [105])

    def test_skips_unbuildable(self):
        w = window(5)
        results = {"s4": "fail", "s2": "unbuildable"}
        sha = next_bisect(w, results)
        self.assertIn(sha, {"s0", "s1", "s3"})
        results.update({"s0": "pass", "s1": "pass", "s3": "unbuildable"})
        self.assertIsNone(next_bisect(w, results))

    def test_done_when_head_passes(self):
        self.assertIsNone(next_bisect(window(3), {"s2": "pass"}))


class ConfirmTests(unittest.TestCase):
    def test_confirmed_when_parent_passes(self):
        r = confirm({"s1": "pass", "s2": "fail", "s3": "fail"}, window(4))
        self.assertEqual(r["status"], "confirmed")
        self.assertEqual(r["culprits"], [102])

    def test_first_commit_uses_lkg_as_passing_parent(self):
        r = confirm({"s0": "fail", "s1": "fail"}, window(3))
        self.assertEqual((r["status"], r["culprits"]), ("confirmed", [100]))

    def test_unprobed_later_commit_keeps_the_verdict_open(self):
        # fail, pass, fail, ?, head: s3 could be a fix (pass), which would make head the culprit.
        w = window(5)
        results = {"s0": "fail", "s1": "pass", "s2": "fail"}
        self.assertEqual(confirm(results, w)["status"], "unconfirmed")
        self.assertEqual(next_bisect(w, results), "s3")
        self.assertEqual(confirm(dict(results, s3="fail"), w)["culprits"], [102])
        self.assertEqual(confirm(dict(results, s3="pass"), w)["culprits"], [104])

    def test_unconfirmed_when_parent_unbuildable(self):
        r = confirm({"s1": "unbuildable", "s2": "fail", "s0": "pass"}, window(3))
        self.assertEqual(r["status"], "unconfirmed")
        self.assertEqual(r["culprits"], [])
        self.assertEqual(r["suspects"], [101, 102])

    def test_failure_reverted_inside_the_window_does_not_hide_the_latest_culprit(self):
        # s1 broke the test and s2 reverted it; s3 broke it again and is what head fails on.
        r = confirm({"s1": "fail", "s2": "pass", "s3": "fail"}, window(4))
        self.assertEqual((r["status"], r["culprits"]), ("confirmed", [103]))
        self.assertEqual(r["earlierFailures"], [101])

    def test_bisect_searches_after_the_latest_pass(self):
        w = window(6)
        results = {"s1": "fail", "s3": "pass", "s5": "fail"}
        self.assertEqual(next_bisect(w, results), "s4")
        results["s4"] = "pass"
        self.assertIsNone(next_bisect(w, results))
        self.assertEqual(confirm(results, w)["culprits"], [105])

    def test_head_is_the_culprit_when_its_parent_passes(self):
        self.assertEqual(confirm({"s0": "pass"}, window(2))["culprits"], [101])

    def test_unconfirmed_when_the_head_failure_does_not_reproduce(self):
        self.assertEqual(confirm({"s1": "pass"}, window(2))["status"], "unconfirmed")

    def test_sync_merge_is_never_the_confirmed_culprit(self):
        w = [StagingCommit(sha="s0", pr=100), StagingCommit(sha="s1", pr=0, kind="sync"),
             StagingCommit(sha="s2", pr=102)]
        r = confirm({"s0": "pass", "s1": "fail", "s2": "fail"}, w)
        self.assertEqual((r["status"], r["culprits"], r["syncCulprit"]), ("unconfirmed", [], "s1"))




class PerTestOutcomeTests(unittest.TestCase):
    EXPECTED = [{"test": "A", "signature": "s1"}, {"test": "B", "signature": "s2"}, {"test": "C", "signature": "s3"}]

    def test_same_signature_fails_another_is_a_different_failure_and_a_run_test_passes(self):
        summary = {"legs": {"x64fre": {"failures": [{"test": "A", "signature": "s1"}, {"test": "B", "signature": "zz"}]}},
                   "changeTestsRun": ["A", "B", "C"]}
        self.assertEqual(classify_probe(self.EXPECTED, summary), {"A": FAIL, "B": DIFFERENT, "C": PASS})
        self.assertEqual(classify_probe(self.EXPECTED, {"legs": {}, "changeTestsRun": ["A"]})["B"], NOT_RUN)

    def test_pre_existing_tests_do_not_decide_a_commit(self):
        lkg = {"A": FAIL, "B": PASS, "C": DIFFERENT}
        self.assertEqual(pre_existing(lkg), {"A"})
        self.assertEqual(aggregate({"A": FAIL, "B": PASS, "C": PASS}, {"A"}), PASS)
        self.assertEqual(aggregate({"A": FAIL, "B": FAIL, "C": PASS}, {"A"}), FAIL)
        self.assertEqual(aggregate({"A": PASS, "B": DIFFERENT, "C": PASS}), DIFFERENT)
        self.assertIsNone(aggregate({"A": FAIL}, {"A"}))
        self.assertIsNone(aggregate({"B": PASS, "C": NOT_RUN}))

    def test_a_different_failure_inside_the_bracket_is_reported_not_blamed(self):
        w = window(4)
        outcome = confirm({"s1": DIFFERENT, "s2": FAIL}, w)
        self.assertEqual(outcome["status"], "unconfirmed")
        self.assertEqual(outcome["differentFailures"], [101])

    def test_the_first_commit_is_not_confirmed_when_the_lkg_does_not_pass(self):
        w = window(2)
        self.assertEqual(confirm({"s0": FAIL}, w)["status"], "confirmed")
        for lkg in (DIFFERENT, None):
            outcome = confirm({"s0": FAIL}, w, lkg)
            self.assertEqual((outcome["status"], outcome["lkgResult"]), ("unconfirmed", lkg or NOT_RUN))


class ProbeSelectorTests(unittest.TestCase):
    def test_a_few_tests_are_probed_by_name(self):
        self.assertEqual(probe_selectors(["N::Tests::A::X", "M.Tests.B.Y", "M.Tests.B.Y"]), ["M.Tests.B.Y", "N::Tests::A::X"])

    def test_many_tests_are_grouped_by_class_so_the_query_fits_the_command_line(self):
        managed = [f"Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ItemsViewTestsWithInputHelper.Case{i}" for i in range(40)]
        native = ["Microsoft::UI::Xaml::Tests::Foundation::Graphics::Image::SvgImageSourceTests::DocumentWidthHeight"]
        selectors = probe_selectors(managed + native)
        self.assertEqual(selectors, ["Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.ItemsViewTestsWithInputHelper.*",
                                     "Microsoft::UI::Xaml::Tests::Foundation::Graphics::Image::SvgImageSourceTests::*"])

if __name__ == "__main__":
    unittest.main()
