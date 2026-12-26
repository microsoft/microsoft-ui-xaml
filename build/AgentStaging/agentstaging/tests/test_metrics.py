from datetime import datetime, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.metrics import pipeline_metrics, reviewer_metrics  # noqa: E402


def _f(sev, title, path="a.cpp", line=10):
    return {"id": title, "severity": sev, "title": title, "path": path, "line": line}


def _run(findings):
    return {"role": "x", "headSha": "h", "baseSha": "b", "policyHash": "p", "complete": True, "findings": findings}


class ReviewerMetricsTests(unittest.TestCase):
    def test_rates(self):
        reviews = [
            # Confirmed blocker, blocked: caught.
            {"primary": _run([_f("P0", "null deref")]), "verifier": _run([_f("P0", "null deref")]),
             "outcome": "blocked", "escaped": False},
            # Disputed blocker refuted by the verifier, then merged cleanly.
            {"primary": _run([_f("P1", "leak in handler")]), "verifier": _run([]), "outcome": "merged",
             "escaped": False},
            # Verifier-only blocker (a primary miss) and the change escaped.
            {"primary": _run([]), "verifier": _run([_f("P1", "race on dispose", "b.cpp")]), "outcome": "merged",
             "escaped": True},
            # No verifier, reverted after merge.
            {"primary": _run([_f("P3", "nit")]), "verifier": None, "outcome": "reverted"},
        ]
        m = reviewer_metrics(reviews)
        self.assertEqual((m["reviews"], m["verified"]), (4, 3))
        self.assertEqual(m["catchRate"], round(1 / 3, 4))        # 3 bad (confirmed, escaped, reverted), 1 caught
        self.assertEqual(m["refutationRate"], 0.5)               # 1 of 2 primary blockers refuted
        self.assertEqual(m["disputeRate"], round(1 / 3, 4))
        self.assertEqual(m["missRate"], 0.5)                     # 1 of 2 verifier blockers missed by primary
        self.assertEqual(m["escapeRate"], round(2 / 3, 4))       # 2 of 3 landed escaped

    def test_empty(self):
        m = reviewer_metrics([])
        self.assertEqual(m["reviews"], 0)
        self.assertIsNone(m["catchRate"])
        self.assertIsNone(m["escapeRate"])


class PipelineMetricsTests(unittest.TestCase):
    def test_metrics(self):
        runs = [
            {"runId": "1", "result": "pass", "startedAt": "2026-12-01T00:00:00Z", "finishedAt": "2026-12-01T01:00:00Z",
             "durations": {"build/x64fre": 1800, "bvt/x64fre": 600}},
            {"runId": "2", "result": "fail", "failureType": "test", "startedAt": "2026-12-01T02:00:00Z",
             "finishedAt": "2026-12-01T04:00:00Z", "durations": {"build/x64fre": 3600}},
            {"runId": "3", "result": "fail", "failureType": "infra", "startedAt": "2026-12-01T05:00:00Z",
             "finishedAt": "2026-12-01T05:30:00Z"},
            {"runId": "4", "result": "pass", "startedAt": "2026-12-01T06:00:00Z", "finishedAt": "2026-12-01T07:00:00Z"},
        ]
        incidents = [
            {"id": "i1", "kind": "staging-break", "openedAt": "2026-12-01T04:00:00Z",
             "resolvedAt": "2026-12-01T07:00:00Z", "revertPlan": {"revert": [101, 102]}},
            {"id": "i2", "kind": "infra", "openedAt": "2026-12-01T05:30:00Z", "revertPlan": {}},
        ]
        promotions = [{"pr": 9, "lkgAt": "2026-12-01T07:00:00Z", "mergedAt": "2026-12-02T07:00:00Z"},
                      {"pr": 10, "openedAt": "2026-12-03T02:30:00Z"}]
        m = pipeline_metrics(runs, incidents, promotions, now=datetime(2026, 12, 1, 9, tzinfo=timezone.utc))
        self.assertEqual((m["runs"], m["passRate"]), (4, 0.5))
        self.assertEqual(m["failuresByType"], {"test": 1, "infra": 1})
        self.assertEqual(m["runDurationMinutes"], {"count": 4, "mean": 67.5, "max": 120.0})
        self.assertEqual(m["stageDurationMinutes"]["build/x64fre"], {"count": 2, "mean": 45.0, "max": 60.0})
        self.assertEqual(m["lkgAgeHours"], {"count": 3, "mean": 4.5, "max": 6.0, "current": 2.0})
        self.assertEqual((m["incidents"], m["incidentsByKind"]), (2, {"staging-break": 1, "infra": 1}))
        self.assertEqual(m["timeToResolveHours"]["mean"], 3.0)
        self.assertEqual(m["reverts"], 2)
        self.assertEqual((m["promotions"], m["promotionsMerged"]), (2, 1))
        self.assertEqual(m["promotionLeadTimeHours"]["mean"], 24.0)

    def test_empty(self):
        m = pipeline_metrics([], [], [])
        self.assertIsNone(m["passRate"])
        self.assertEqual(m["lkgAgeHours"], {"count": 0, "mean": None, "max": None, "current": None})


if __name__ == "__main__":
    unittest.main()
