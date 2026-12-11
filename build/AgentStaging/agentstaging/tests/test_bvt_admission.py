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


if __name__ == "__main__":
    unittest.main()
