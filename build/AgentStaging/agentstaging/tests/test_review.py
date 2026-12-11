from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.review import decide, normalize_review, not_applicable, revert_only_verdict  # noqa: E402

POLICY = {"review": {"blockingSeverities": ["critical", "high"]}}
NOW = datetime(2026, 12, 11, 10, 0, tzinfo=timezone.utc)


def finding(title, severity="P2", path="dxaml/a.cpp", line=10, wrap=False):
    item = {"id": title[:8], "title": title, "severity": severity, "anchor": {"path": path, "line": line}}
    return {"finding": item} if wrap else item


def run(role, findings=(), complete=True, head="h1", base="b1", policy="p1", clean=None):
    raw = {"status": "done" if complete else "failed", "request_complete": complete,
           "operation_complete": complete, "findings": list(findings), "coverage_gaps": []}
    if clean is not None:
        raw["clean"] = clean
    return normalize_review(raw, role, head, base, policy)


def verdicts(primary, verifier, elapsed=timedelta(minutes=10)):
    return decide(primary, verifier, POLICY, NOW, NOW - elapsed)


class NormalizeTests(unittest.TestCase):
    def test_wrapped_and_plain_findings(self):
        r = run("primary", [finding("Null deref", "P1", "dxaml\\x.cpp", 5, wrap=True), finding("Nit", "low")])
        self.assertTrue(r.complete)
        self.assertEqual([(f["severity"], f["path"], f["line"]) for f in r.findings],
                         [("P1", "dxaml/x.cpp", 5), ("P3", "dxaml/a.cpp", 10)])
        self.assertEqual((r.headSha, r.baseSha, r.policyHash), ("h1", "b1", "p1"))

    def test_complete_requires_both_flags(self):
        raw = {"request_complete": True, "operation_complete": False, "findings": []}
        self.assertFalse(normalize_review(raw, "primary", "h", "b", "p").complete)

    def test_not_clean_without_findings_is_incomplete(self):
        self.assertFalse(run("primary", clean=False).complete)


class DecideTests(unittest.TestCase):
    def test_both_clean_signs_off(self):
        p, v = verdicts(run("primary"), run("verifier"))
        self.assertEqual((p.name, p.conclusion), ("winui-agent-review/primary", "success"))
        self.assertEqual((v.name, v.conclusion), ("winui-agent-review/verifier", "success"))

    def test_only_p3_passes(self):
        p, v = verdicts(run("primary", [finding("Style nit", "P3")]), run("verifier"))
        self.assertEqual((p.conclusion, v.conclusion), ("success", "success"))

    def test_confirmed_blocker_with_nearby_line_and_similar_title_fails(self):
        p, v = verdicts(run("primary", [finding("Use after free in Measure", "P1", line=10)]),
                        run("verifier", [finding("Use-after-free in Measure()", "high", line=13)]))
        self.assertEqual((p.conclusion, v.conclusion), ("failure", "failure"))
        self.assertIn("Confirmed", p.summary)

    def test_line_outside_tolerance_is_disputed_plus_miss(self):
        p, _ = verdicts(run("primary", [finding("Use after free", "P1", line=10)]),
                        run("verifier", [finding("Use after free", "P1", line=14)]))
        self.assertEqual(p.conclusion, "failure")
        self.assertIn("Missed by primary", p.summary)

    def test_disputed_blocker_is_action_required(self):
        p, v = verdicts(run("primary", [finding("Leak", "P0")]), run("verifier"))
        self.assertEqual((p.conclusion, v.conclusion), ("action_required", "action_required"))
        self.assertIn("Disputed", p.summary)

    def test_verifier_only_blocker_fails(self):
        p, v = verdicts(run("primary"), run("verifier", [finding("Race on dispatcher", "P1")]))
        self.assertEqual(v.conclusion, "failure")
        self.assertIn("Missed by primary", v.summary)

    def test_any_p2_is_action_required(self):
        p, v = verdicts(run("primary"), run("verifier", [finding("Missing test", "P2")]))
        self.assertEqual((p.conclusion, v.conclusion), ("action_required", "action_required"))

    def test_incomplete_primary_never_falls_back_to_clean(self):
        p, v = verdicts(run("primary", complete=False), run("verifier"))
        self.assertEqual((p.conclusion, p.title), ("failure", "Review incomplete"))
        self.assertEqual(v.conclusion, "success")

    def test_incomplete_verifier_fails_verifier_check(self):
        p, v = verdicts(run("primary"), run("verifier", complete=False))
        self.assertEqual((p.conclusion, v.conclusion, v.title), ("success", "failure", "Review incomplete"))

    def test_verifier_missing_is_pending_and_times_out_pending(self):
        p, v = verdicts(run("primary"), None, timedelta(minutes=89))
        self.assertEqual((p.conclusion, v.conclusion, v.title), ("success", "pending", "Waiting for verifier"))
        _, v = verdicts(run("primary"), None, timedelta(minutes=90))
        self.assertEqual((v.conclusion, v.title), ("pending", "Verifier timed out"))
        self.assertIn("timeout", v.summary)

    def test_mismatched_binding_is_stale(self):
        for kwargs in ({"head": "h2"}, {"base": "b2"}, {"policy": "p2"}):
            p, v = verdicts(run("primary"), run("verifier", **kwargs))
            self.assertEqual((p.conclusion, v.conclusion), ("failure", "failure"))
            self.assertIn("stale", p.title.lower())

    def test_not_applicable_and_revert_only(self):
        self.assertEqual(not_applicable("h").conclusion, "success")
        self.assertEqual(not_applicable("h").title, "Not applicable")
        self.assertEqual(revert_only_verdict(True, "h").conclusion, "success")
        self.assertEqual(revert_only_verdict(False, "h").conclusion, "failure")


if __name__ == "__main__":
    unittest.main()
