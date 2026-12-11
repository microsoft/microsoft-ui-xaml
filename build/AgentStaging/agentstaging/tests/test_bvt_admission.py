from datetime import datetime, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.bvt_admission import evaluate  # noqa: E402

NOW = datetime(2026, 12, 11, tzinfo=timezone.utc)


def names(result, bucket):
    return [(e["test"], e["arch"]) for e in result[bucket]]


class BvtAdmissionTests(unittest.TestCase):
    def test_full_and_provisional_per_arch(self):
        stats = {"A": {"x64fre": {"runs": 200, "failures": 1}, "arm64fre": {"runs": 40, "failures": 0}},
                 "B": {"x64fre": {"runs": 199, "failures": 0}}}
        result = evaluate(stats, set(), NOW)
        self.assertEqual(names(result, "admit"), [("A", "x64fre")])
        self.assertEqual(names(result, "provisional"), [("A", "arm64fre"), ("B", "x64fre")])

    def test_threshold_edges(self):
        stats = {"Rate": {"x64fre": {"runs": 200, "failures": 2, "lastFailureOnLkg": True}},
                 "Short": {"x64fre": {"runs": 29, "failures": 0}}}
        result = evaluate(stats, set(), NOW)
        self.assertEqual(names(result, "demote"), [("Rate", "x64fre")])
        self.assertEqual(names(result, "keep"), [("Short", "x64fre")])

    def test_demote_needs_baseline_evidence(self):
        stats = {"T": {"x64fre": {"runs": 100, "failures": 5, "lastFailureOnLkg": False},
                       "arm64fre": {"runs": 100, "failures": 5, "lastFailureOnLkg": True}}}
        result = evaluate(stats, set(), NOW)
        self.assertEqual(names(result, "demote"), [("T", "arm64fre")])
        self.assertEqual(names(result, "keep"), [("T", "x64fre")])

    def test_frozen_never_demoted(self):
        stats = {"T": {"x64fre": {"runs": 100, "failures": 5, "lastFailureOnLkg": True}},
                 "U": {"arm64fre": {"runs": 100, "failures": 5, "lastFailureOnLkg": True}}}
        result = evaluate(stats, {"T", "U@arm64fre"}, NOW)
        self.assertEqual(result["demote"], [])
        self.assertIn("frozen", result["keep"][0]["reason"])

    def test_provisional_demoted_on_single_lkg_failure(self):
        stats = {"P": {"x64fre": {"runs": 31, "failures": 1, "lastFailureOnLkg": True}}}
        self.assertEqual(names(evaluate(stats, set(), NOW), "demote"), [("P", "x64fre")])


class QuarantineTests(unittest.TestCase):
    MANIFEST = {"tests": [{"name": "Microsoft.UI.Xaml.Tests.FooTests.Launch"},
                          {"name": "WPF.Microsoft::UI::Xaml::Tests::BarTests::Render"}]}

    def test_no_quarantine_keeps_plain_bvt_query(self):
        from agentstaging import bvt_admission

        self.assertEqual(bvt_admission.bvt_query({"tests": []}), "@BVT='True'")

    def test_quarantined_tests_are_excluded_by_name(self):
        import copy
        from agentstaging import bvt_admission

        manifest, added = bvt_admission.quarantine(copy.deepcopy(self.MANIFEST),
                                                   ["WPF.Microsoft::UI::Xaml::Tests::BarTests::Render",
                                                    "Microsoft.UI.Xaml.Tests.FooTests.Launch"], "flaky", "2026-12-11")
        self.assertEqual(len(added), 2)
        self.assertEqual(bvt_admission.bvt_query(manifest),
                         "(@BVT='True') AND NOT (@Name='*FooTests.Launch' OR @Name='*BarTests::Render')")
        manifest, released = bvt_admission.release(manifest, ["Microsoft.UI.Xaml.Tests.FooTests.Launch"])
        self.assertEqual(released, ["Microsoft.UI.Xaml.Tests.FooTests.Launch"])
        self.assertEqual(bvt_admission.bvt_query(manifest), "(@BVT='True') AND NOT (@Name='*BarTests::Render')")

    def test_unknown_test_cannot_be_quarantined(self):
        import copy
        from agentstaging import bvt_admission

        with self.assertRaises(ValueError):
            bvt_admission.quarantine(copy.deepcopy(self.MANIFEST), ["Not.In.Manifest"], "flaky", "2026-12-11")


if __name__ == "__main__":
    unittest.main()
